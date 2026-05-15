#include "codex_fetcher.h"
#include <ArduinoJson.h>
#include <string.h>
#include <stdio.h>

#ifndef UNIT_TEST
#include <Arduino.h>
#include "settings.h"
#include "net.h"
#include <time.h>
#endif

namespace usage {

static uint8_t clampPct(int v) {
  if (v < 0) return 0;
  if (v > 100) return 100;
  return (uint8_t)v;
}

static bool fillWindow(JsonVariantConst v, Window& w) {
  if (v.isNull() || !v.is<JsonObjectConst>()) { w.present = false; return false; }
  JsonObjectConst o = v.as<JsonObjectConst>();
  w.utilization_percent = clampPct(o["used_percent"].as<int>());
  w.resets_at = o["reset_at"].as<int64_t>();
  w.present = true;
  return true;
}

bool parseCodexUsage(const char* body, SourceState& st) {
  JsonDocument doc;
  if (deserializeJson(doc, body)) return false;
  if (!doc["rate_limit"].is<JsonObjectConst>()) return false;
  JsonObjectConst rl = doc["rate_limit"].as<JsonObjectConst>();
  if (!fillWindow(rl["primary_window"], st.session)) return false;
  fillWindow(rl["secondary_window"], st.weekly);   // may set absent
  return true;
}

bool parseCodexAuthSession(const char* body, char* out, size_t out_size) {
  if (out_size == 0) return false;
  out[0] = '\0';
  JsonDocument doc;
  if (deserializeJson(doc, body)) return false;
  const char* tok = doc["accessToken"].as<const char*>();
  if (!tok || tok[0] == '\0') return false;
  strncpy(out, tok, out_size - 1);
  out[out_size - 1] = '\0';
  return true;
}

#ifndef UNIT_TEST
void fetchCodex(Settings& settings, const char* user_agent, SourceState& st) {
  String cookie = settings.codexCookie();
  if (cookie.length() == 0) {
    st.status = Status::STALE_AUTH;
    snprintf(st.last_error, sizeof(st.last_error), "missing codex cookie");
    return;
  }

  // ESP32 can't read chatgpt.com/api/auth/session reliably, so the bearer is
  // supplied externally via secrets.h seed or USB serial refresh.
  String bearer = settings.codexBearer();
  if (bearer.length() == 0) {
    st.status = Status::STALE_AUTH;
    snprintf(st.last_error, sizeof(st.last_error), "missing codex bearer");
    return;
  }

  // Single HTTPS call: cookies + bearer → usage JSON.
  FetchResult usage = httpsGetWithCookies(
      "https://chatgpt.com/backend-api/codex/usage", cookie,
      String(user_agent), bearer);
  st.last_http_status = usage.http_status;
  st.last_fetch_outcome = (uint8_t)usage.outcome;
  snprintf(st.last_error, sizeof(st.last_error), "%s",
           usage.body.substring(0, sizeof(st.last_error) - 1).c_str());
  switch (usage.outcome) {
    case FetchOutcome::Ok:
      if (parseCodexUsage(usage.body.c_str(), st)) {
        st.status = Status::OK;
        st.last_error[0] = '\0';
        st.last_success_at = time(nullptr);
        if (usage.merged_cookie.length()) settings.updateCodexCookie(usage.merged_cookie);
      } else {
        st.status = Status::UNREACHABLE;
        snprintf(st.last_error, sizeof(st.last_error), "parse failed: %s",
                 usage.body.substring(0, 120).c_str());
      }
      break;
    case FetchOutcome::BadAuth:             st.status = Status::STALE_AUTH; break;
    case FetchOutcome::BlockedByCloudflare: st.status = Status::BLOCKED_BY_CLOUDFLARE; break;
    case FetchOutcome::Unreachable:         st.status = Status::UNREACHABLE; break;
  }
}
#endif  // !UNIT_TEST

}  // namespace usage
