#pragma once
#include <Arduino.h>

namespace usage {

class Settings {
 public:
  void begin();          // opens NVS namespace "usage"

  // WiFi
  String wifiSsid();
  String wifiPassword();
  void   setWifi(const String& ssid, const String& password);
  bool   hasWifi();

  // Claude
  String claudeCookie();
  String claudeOrg();
  void   setClaude(const String& cookie, const String& org);
  bool   hasClaude();

  // Codex (cookie + pre-fetched bearer — ESP32 can't read /api/auth/session
  // reliably, so the bearer is supplied externally via secrets.h or portal)
  String codexCookie();
  String codexBearer();
  void   setCodex(const String& cookie);
  void   setCodexBearer(const String& bearer);
  bool   hasCodex();
  bool   hasCodexBearer();
  void   clearCodex();

  // Set-Cookie merge (called by fetchers after each successful HTTP)
  void   updateClaudeCookie(const String& serialized);
  void   updateCodexCookie(const String& serialized);

  // Factory reset
  void   clearAll();
};

}  // namespace usage
