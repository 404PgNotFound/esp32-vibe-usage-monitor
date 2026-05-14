#include "settings.h"
#include <Preferences.h>

namespace usage {

static Preferences prefs;

void Settings::begin() { prefs.begin("usage", false); }

String Settings::wifiSsid()      { return prefs.getString("wifi_ssid", ""); }
String Settings::wifiPassword()  { return prefs.getString("wifi_pw", ""); }
void   Settings::setWifi(const String& s, const String& p) {
  prefs.putString("wifi_ssid", s);
  prefs.putString("wifi_pw", p);
}
bool Settings::hasWifi() { return wifiSsid().length() > 0; }

String Settings::claudeCookie() { return prefs.getString("c_cookie", ""); }
String Settings::claudeOrg()    { return prefs.getString("c_org", ""); }
void Settings::setClaude(const String& c, const String& o) {
  prefs.putString("c_cookie", c);
  prefs.putString("c_org", o);
}
bool Settings::hasClaude() { return claudeCookie().length() > 0; }

String Settings::codexCookie() { return prefs.getString("x_cookie", ""); }
void   Settings::setCodex(const String& c) { prefs.putString("x_cookie", c); }
bool   Settings::hasCodex() { return codexCookie().length() > 0; }

void Settings::updateClaudeCookie(const String& s) { prefs.putString("c_cookie", s); }
void Settings::updateCodexCookie(const String& s)  { prefs.putString("x_cookie", s); }

void Settings::clearAll() { prefs.clear(); }

}  // namespace usage
