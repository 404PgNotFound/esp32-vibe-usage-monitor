#include "claude_fetcher.h"
#include <ArduinoJson.h>
#include <time.h>
#include <stdio.h>
#include <math.h>

#ifndef UNIT_TEST
#include <Arduino.h>
#include "settings.h"
#include "net.h"
#endif

namespace usage {

// Portable UTC mktime: converts a UTC struct tm to unix seconds without
// relying on timegm (absent in newlib/ESP-IDF) or the local timezone.
// Uses the standard day-count formula; leap-year aware.
static int64_t mktime_utc(const struct tm& t) {
  // Days in each month (non-leap). Index 0..11.
  static const int kDpm[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
  int y = t.tm_year + 1900;
  int m = t.tm_mon + 1;   // 1..12
  int d = t.tm_mday;

  // Count days from 1970-01-01 to start of year y.
  // days = 365*(y-1970) + leap-days before y
  int64_t days = (int64_t)365 * (y - 1970);
  // Leap days: years divisible by 4, minus centuries, plus 400s — up to (but
  // not including) year y, from base 1968 (first leap >= 1970 reference).
  int y1 = y - 1;
  days += (y1/4 - 1968/4) - (y1/100 - 1968/100) + (y1/400 - 1968/400);

  // Add days for completed months in year y.
  bool leap = (y%4==0 && (y%100!=0 || y%400==0));
  for (int i = 0; i < m - 1; ++i) {
    days += kDpm[i];
    if (i == 1 && leap) ++days;  // Feb in a leap year
  }
  days += d - 1;

  return days * 86400LL
       + (int64_t)t.tm_hour * 3600LL
       + (int64_t)t.tm_min  * 60LL
       + (int64_t)t.tm_sec;
}

// Parses YYYY-MM-DDTHH:MM:SS and ignores anything after (".microsec+00:00" or "Z").
// Assumes UTC — all observed Claude responses use Z or +00:00.
static int64_t parseIso8601(const char* s) {
  if (!s) return 0;
  struct tm t{};
  if (sscanf(s, "%d-%d-%dT%d:%d:%d",
             &t.tm_year, &t.tm_mon, &t.tm_mday,
             &t.tm_hour, &t.tm_min, &t.tm_sec) != 6) return 0;
  t.tm_year -= 1900; t.tm_mon -= 1;
  return mktime_utc(t);
}

static uint8_t roundPct(double v) {
  if (v <= 0) return 0;
  if (v >= 100) return 100;
  return (uint8_t)(v + 0.5);
}

static bool fillWindow(JsonVariantConst v, Window& w) {
  if (v.isNull() || !v.is<JsonObjectConst>()) { w.present = false; return false; }
  JsonObjectConst o = v.as<JsonObjectConst>();
  w.utilization_percent = roundPct(o["utilization"].as<double>());
  w.resets_at = parseIso8601(o["resets_at"].as<const char*>());
  w.present = true;
  return true;
}

bool parseClaudeJson(const char* body, SourceState& st) {
  JsonDocument doc;
  if (deserializeJson(doc, body)) return false;
  if (!doc["five_hour"].is<JsonObjectConst>()) return false;
  fillWindow(doc["five_hour"], st.session);
  fillWindow(doc["seven_day"], st.weekly);   // may set weekly.present = false
  return true;
}

#ifndef UNIT_TEST
void fetchClaude(Settings& settings, const char* user_agent, SourceState& st) {
  String org = settings.claudeOrg();
  if (org.length() == 0) { st.status = Status::STALE_AUTH; return; }
  String url = "https://claude.ai/api/organizations/" + org + "/usage";
  FetchResult r = httpsGetWithCookies(url, settings.claudeCookie(), String(user_agent));
  switch (r.outcome) {
    case FetchOutcome::Ok:
      if (parseClaudeJson(r.body.c_str(), st)) {
        st.status = Status::OK;
        st.last_success_at = time(nullptr);
        if (r.merged_cookie.length()) settings.updateClaudeCookie(r.merged_cookie);
      } else {
        st.status = Status::UNREACHABLE;
      }
      break;
    case FetchOutcome::BadAuth:             st.status = Status::STALE_AUTH; break;
    case FetchOutcome::BlockedByCloudflare: st.status = Status::BLOCKED_BY_CLOUDFLARE; break;
    case FetchOutcome::Unreachable:         st.status = Status::UNREACHABLE; break;
  }
}
#endif  // !UNIT_TEST

}  // namespace usage
