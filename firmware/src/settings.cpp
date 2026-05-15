#include "settings.h"
#include <Preferences.h>
#include <SPIFFS.h>

namespace usage {

static Preferences prefs;

// NVS's putString is capped at ~4000 bytes. Codex cookies (with the
// next-auth session JWT) exceed this. We chunk long values across
// keys like `<base>_n` (count) + `<base>_0`, `<base>_1`, ...
// Chunk size stays well below the 4000-byte cap.
static constexpr size_t kChunk = 3000;

static String chunkKey(const char* base, uint8_t i) {
  char buf[24];
  snprintf(buf, sizeof(buf), "%.10s_%u", base, (unsigned)i);
  return String(buf);
}
static String countKey(const char* base) {
  char buf[24];
  snprintf(buf, sizeof(buf), "%.10s_n", base);
  return String(buf);
}

static void removeKey(const char* key) {
  if (prefs.isKey(key)) prefs.remove(key);
}

static void clearChunks(const char* base) {
  String ck = countKey(base);
  uint8_t old_n = prefs.getUChar(ck.c_str(), 0);
  for (uint8_t i = 0; i < old_n; i++) removeKey(chunkKey(base, i).c_str());
  // Also clear a bounded set of possible stale chunks. Failed/interrupted
  // writes can leave chunk keys behind even when the count key is missing.
  for (uint8_t i = 0; i < 10; i++) removeKey(chunkKey(base, i).c_str());
  removeKey(ck.c_str());
}

static void putChunked(const char* base, const String& v) {
  clearChunks(base);
  uint8_t n = (uint8_t)((v.length() + kChunk - 1) / kChunk);
  if (n == 0) return;
  for (uint8_t i = 0; i < n; i++) {
    prefs.putString(chunkKey(base, i).c_str(),
                    v.substring((size_t)i * kChunk, (size_t)(i + 1) * kChunk));
  }
  prefs.putUChar(countKey(base).c_str(), n);
}

static String getChunked(const char* base) {
  uint8_t n = prefs.getUChar(countKey(base).c_str(), 0);
  if (n == 0) return String();
  String s;
  s.reserve((size_t)n * kChunk);
  for (uint8_t i = 0; i < n; i++) {
    s += prefs.getString(chunkKey(base, i).c_str(), "");
  }
  return s;
}

static bool hasChunked(const char* base) {
  return prefs.getUChar(countKey(base).c_str(), 0) > 0;
}

static String filePath(const char* base) {
  return String("/") + base + ".txt";
}

static String getFileValue(const char* base) {
  String path = filePath(base);
  if (!SPIFFS.exists(path)) return String();
  File f = SPIFFS.open(path, "r");
  if (!f) return String();
  String s;
  s.reserve(f.size());
  while (f.available()) s += (char)f.read();
  f.close();
  return s;
}

static void putFileValue(const char* base, const String& v) {
  String path = filePath(base);
  if (v.length() == 0) {
    SPIFFS.remove(path);
    return;
  }
  File f = SPIFFS.open(path, "w");
  if (!f) return;
  f.print(v);
  f.close();
}

static void clearFileValue(const char* base) {
  SPIFFS.remove(filePath(base));
}

static String getLargeValue(const char* base) {
  String s = getFileValue(base);
  if (s.length() > 0) return s;
  return getChunked(base);
}

static void putLargeValue(const char* base, const String& v) {
  clearChunks(base);
  putFileValue(base, v);
}

static bool hasLargeValue(const char* base) {
  return getFileValue(base).length() > 0 || hasChunked(base);
}

void Settings::begin() {
  prefs.begin("usage", false);
  SPIFFS.begin(true);
}

String Settings::wifiSsid()      { return prefs.getString("wifi_ssid", ""); }
String Settings::wifiPassword()  { return prefs.getString("wifi_pw", ""); }
void   Settings::setWifi(const String& s, const String& p) {
  prefs.putString("wifi_ssid", s);
  prefs.putString("wifi_pw", p);
}
bool Settings::hasWifi() { return wifiSsid().length() > 0; }

String Settings::claudeCookie() { return getLargeValue("c_cookie"); }
String Settings::claudeOrg()    { return prefs.getString("c_org", ""); }
void Settings::setClaude(const String& c, const String& o) {
  putLargeValue("c_cookie", c);
  prefs.putString("c_org", o);
}
bool Settings::hasClaude() { return hasLargeValue("c_cookie"); }

String Settings::codexCookie() { return getLargeValue("x_cookie"); }
String Settings::codexBearer() {
  String file = getFileValue("x_bearer");
  if (file.length() > 0) return file;
  String chunked = getChunked("x_bearer");
  if (chunked.length() > 0) return chunked;
  return prefs.getString("x_bearer", "");
}
void   Settings::setCodex(const String& c) { putLargeValue("x_cookie", c); }
void   Settings::setCodexBearer(const String& b) {
  removeKey("x_bearer");
  putLargeValue("x_bearer", b);
}
bool   Settings::hasCodex() { return hasLargeValue("x_cookie"); }
bool   Settings::hasCodexBearer() { return codexBearer().length() > 0; }
void   Settings::clearCodex() {
  clearFileValue("x_cookie");
  clearFileValue("x_bearer");
  clearChunks("x_cookie");
  clearChunks("x_bearer");
  removeKey("x_bearer");
}

void Settings::updateClaudeCookie(const String& s) { putLargeValue("c_cookie", s); }
void Settings::updateCodexCookie(const String& s)  { putLargeValue("x_cookie", s); }

void Settings::clearAll() {
  prefs.clear();
  clearFileValue("c_cookie");
  clearFileValue("x_cookie");
  clearFileValue("x_bearer");
}

}  // namespace usage
