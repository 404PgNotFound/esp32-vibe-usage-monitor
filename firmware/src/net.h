#pragma once
#include <Arduino.h>

namespace usage {

enum class FetchOutcome : uint8_t {
  Ok = 0,
  BadAuth,                // 401/403 JSON
  BlockedByCloudflare,
  Unreachable,
};

struct FetchResult {
  FetchOutcome outcome = FetchOutcome::Unreachable;
  int          http_status = 0;
  String       body;
  String       merged_cookie;   // updated cookie blob to persist (after Set-Cookie merge)
};

// `bearer` is optional — if non-empty, an `Authorization: Bearer <bearer>`
// header is added. Codex needs it; Claude doesn't.
FetchResult httpsGetWithCookies(const String& url,
                                const String& cookie,
                                const String& user_agent,
                                const String& bearer = String());

// Returns true once WiFi is connected (blocks up to timeout_ms).
bool ensureWifi(const String& ssid, const String& psk, uint32_t timeout_ms = 30000);

}  // namespace usage
