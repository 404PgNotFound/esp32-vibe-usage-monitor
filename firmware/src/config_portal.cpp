#include "config_portal.h"
#include "settings.h"
#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <DNSServer.h>
#include <SPIFFS.h>

namespace usage {

static AsyncWebServer server(80);
static DNSServer dns;

static String apName() {
  uint8_t mac[6]; WiFi.macAddress(mac);
  char buf[32]; snprintf(buf, sizeof(buf), "claude-monitor-%02X%02X", mac[4], mac[5]);
  return String(buf);
}

void runConfigPortal(Settings& settings) {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(apName().c_str());
  Serial.printf("[portal] AP %s ip=%s\n",
                apName().c_str(), WiFi.softAPIP().toString().c_str());

  SPIFFS.begin(true);
  dns.start(53, "*", WiFi.softAPIP());

  server.on("/", HTTP_GET, [](AsyncWebServerRequest* req) {
    req->send(SPIFFS, "/portal.html", "text/html");
  });
  auto redirect = [](AsyncWebServerRequest* req) {
    AsyncWebServerResponse* r = req->beginResponse(302, "text/plain", "");
    r->addHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
    req->send(r);
  };
  server.on("/generate_204", HTTP_GET, redirect);
  server.on("/hotspot-detect.html", HTTP_GET, redirect);
  server.on("/ncsi.txt", HTTP_GET, redirect);
  server.onNotFound(redirect);

  server.on("/save", HTTP_POST, [&settings](AsyncWebServerRequest* req) {
    if (!req->hasParam("ssid", true) || !req->hasParam("psk", true)) {
      req->send(400, "text/plain", "missing fields"); return;
    }
    settings.setWifi(req->getParam("ssid", true)->value(),
                     req->getParam("psk", true)->value());
    if (req->hasParam("claude_cookie", true)) {
      settings.setClaude(req->getParam("claude_cookie", true)->value(),
                         req->hasParam("claude_org", true)
                           ? req->getParam("claude_org", true)->value()
                           : String(""));
    }
    if (req->hasParam("codex_cookie", true)) {
      settings.setCodex(req->getParam("codex_cookie", true)->value());
    }
    if (req->hasParam("codex_bearer", true)) {
      String bearer = req->getParam("codex_bearer", true)->value();
      bearer.trim();
      if (bearer.length() > 0) settings.setCodexBearer(bearer);
    }
    req->send(200, "text/html",
              "<h1>Saved. Rebooting&hellip;</h1>");
    delay(800);
    ESP.restart();
  });

  server.begin();
  Serial.println("[portal] running; connect to the AP and open any URL");
  while (true) { dns.processNextRequest(); delay(10); }
}

}  // namespace usage
