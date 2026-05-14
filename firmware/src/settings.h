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

  // Codex
  String codexCookie();
  void   setCodex(const String& cookie);
  bool   hasCodex();

  // Set-Cookie merge (called by fetchers after each successful HTTP)
  void   updateClaudeCookie(const String& serialized);
  void   updateCodexCookie(const String& serialized);

  // Factory reset
  void   clearAll();
};

}  // namespace usage
