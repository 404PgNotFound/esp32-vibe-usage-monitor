#include "net.h"
#include "cookies.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

namespace usage {

bool ensureWifi(const String& ssid, const String& psk, uint32_t timeout_ms) {
  if (WiFi.status() == WL_CONNECTED) return true;
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid.c_str(), psk.c_str());
  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < timeout_ms) {
    delay(250);
  }
  return WiFi.status() == WL_CONNECTED;
}

static bool looksLikeCloudflareBlock(const String& body, const String& ct, int status) {
  if (status == 403) return true;
  if (ct.indexOf("text/html") >= 0 &&
      (body.indexOf("cf-chl") >= 0 || body.indexOf("Just a moment") >= 0 ||
       body.indexOf("Cloudflare") >= 0)) return true;
  return false;
}

FetchResult httpsGetWithCookies(const String& url, const String& cookie,
                                const String& user_agent,
                                const String& bearer) {
  FetchResult r;

  WiFiClientSecure client;
  client.setInsecure();          // CA-bundle pinning is post-v1
  client.setTimeout(15000);

  HTTPClient http;
  if (!http.begin(client, url)) return r;
  http.setTimeout(20000);

  http.addHeader("Cookie", cookie);
  http.addHeader("User-Agent", user_agent);
  http.addHeader("Accept", "application/json");
  if (url.indexOf("claude.ai") >= 0) {
    http.addHeader("Referer", "https://claude.ai/settings/usage");
  }
  if (bearer.length() > 0) {
    http.addHeader("Authorization", "Bearer " + bearer);
  }
  const char* hdrs[] = {"content-type", "cf-mitigated", "set-cookie"};
  http.collectHeaders(hdrs, 3);

  int status = http.GET();
  r.http_status = status;

  if (status <= 0) { http.end(); return r; }   // Unreachable

  String body = http.getString();
  String ct   = http.header("content-type");
  String cf   = http.header("cf-mitigated");
  String sc   = http.header("set-cookie");
  r.body = body;

  // Merge Set-Cookie into the jar
  CookieJar jar;
  jar.parseHeader(cookie.c_str());
  if (sc.length()) jar.applySetCookie(sc.c_str());
  r.merged_cookie = jar.toHeader().c_str();

  if (cf.length() > 0 || looksLikeCloudflareBlock(body, ct, status)) {
    r.outcome = FetchOutcome::BlockedByCloudflare;
  } else if (status == 401 || status == 403) {
    r.outcome = FetchOutcome::BadAuth;
  } else if (status >= 200 && status < 300 && ct.indexOf("application/json") >= 0) {
    r.outcome = FetchOutcome::Ok;
  } else {
    r.outcome = FetchOutcome::Unreachable;
  }

  http.end();
  return r;
}

}  // namespace usage
