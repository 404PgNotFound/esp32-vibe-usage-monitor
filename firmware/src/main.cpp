#include <Arduino.h>
#include <TFT_eSPI.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <time.h>
#include <string.h>

#include "snapshot.h"
#include "settings.h"
#include "config_portal.h"
#include "net.h"
#include "serial_refresh.h"
#include "claude_fetcher.h"
#include "codex_fetcher.h"
#include "ui_format.h"
#include "ui_render.h"
#include "ui_state.h"
#include "button.h"

// Optional dev convenience: if secrets.h exists (built by tools/build_secrets.py)
// and NVS is empty on first boot, seed credentials from it. Production users
// without secrets.h use the captive portal as documented.
#if __has_include("../secrets.h")
#include "../secrets.h"
#define HAVE_SECRETS 1
#endif

using namespace usage;

static TFT_eSPI      tft;
static Renderer      renderer(tft);
static Settings      settings;
static UiState       ui_state;
static ButtonFSM     button_fsm;
static UsageSnapshot snap;

// Firefox UA — matches the cookies' originating browser; the Task 2 spike
// confirmed Cloudflare passes the device through with this UA.
static const char* kUserAgent =
  "Mozilla/5.0 (X11; Linux x86_64; rv:135.0) Gecko/20100101 Firefox/135.0";

static constexpr uint32_t kSyncIntervalMs   = 30000;
static constexpr uint32_t kRenderIntervalMs = 1000;
static constexpr int      kButtonPin        = 0;   // CYD BOOT button

static uint32_t last_sync_ms   = 0;
static uint32_t last_render_ms = 0;

static void showBootMessage(const char* title, const char* sub) {
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextDatum(TL_DATUM);
  tft.setFreeFont(&FreeSansBold12pt7b);
  tft.drawString(title, 20, 80);
  tft.setFreeFont(&FreeSans9pt7b);
  tft.drawString(sub, 20, 120);
}

static void enterConfigMode() {
  showBootMessage("CONFIG MODE", "Connect to AP claude-monitor-XXXX");
  runConfigPortal(settings);  // never returns
}

#ifdef HAVE_SECRETS
static void seedFromSecretsIfEmpty() {
  // Per-field seed: fills any individual field NVS doesn't have. Serial refresh
  // owns routine Codex rotation, so boot must not rewrite large Codex blobs on
  // every USB reconnect/reset.
  if (strlen(WIFI_SSID) == 0) return;
  bool wrote = false;
  if (!settings.hasWifi())   { settings.setWifi(WIFI_SSID, WIFI_PASSWORD); wrote = true; }
  if (!settings.hasClaude()) { settings.setClaude(CLAUDE_COOKIE, CLAUDE_ORG_UUID); wrote = true; }
  if (!settings.hasCodexBearer() && strlen(CODEX_BEARER) > 0)
    { settings.setCodexBearer(CODEX_BEARER); wrote = true; }
  if (!settings.hasCodex() && strlen(CODEX_COOKIE) > 0)
    { settings.setCodex(CODEX_COOKIE); wrote = true; }
  if (wrote) Serial.println("[boot] seeded NVS from secrets.h");
}
#else
static void seedFromSecretsIfEmpty() {}
#endif

static void syncOnce() {
  if (settings.hasClaude()) fetchClaude(settings, kUserAgent, snap.claude);
  if (settings.hasCodex())  fetchCodex (settings, kUserAgent, snap.codex);
  Serial.printf("[sync] claude=%d codex=%d  free=%u\n",
                (int)snap.claude.status, (int)snap.codex.status,
                (unsigned)ESP.getFreeHeap());
}

static void serialRefreshWindow(uint32_t ms) {
  uint32_t start = millis();
  while (millis() - start < ms) {
    pollSerialRefresh(settings);
    delay(10);
  }
  start = millis();
  while (serialRefreshActive() && millis() - start < 25000) {
    pollSerialRefresh(settings);
    delay(10);
  }
}

static const char* statusStr(Status s) {
  switch (s) {
    case Status::OK:                    return "ok";
    case Status::STALE_AUTH:            return "stale-auth";
    case Status::BLOCKED_BY_CLOUDFLARE: return "cf-blocked";
    case Status::UNREACHABLE:           return "unreachable";
    case Status::NEVER_SYNCED:          return "never";
  }
  return "?";
}

static void renderOnce() {
  int64_t now = time(nullptr);
  RenderModel m = formatRender(snap, ui_state.screen(), now);

  time_t t = (time_t)now; struct tm lt; localtime_r(&t, &lt);
  snprintf(m.clock, sizeof(m.clock), "%02d:%02d", lt.tm_hour, lt.tm_min);
  m.wifi_rssi = WiFi.RSSI();

  if (m.screen == Screen::Diagnostics) {
    snprintf(m.diag_ip,   sizeof(m.diag_ip),   "%s", WiFi.localIP().toString().c_str());
    snprintf(m.diag_ssid, sizeof(m.diag_ssid), "%s", settings.wifiSsid().c_str());
    m.diag_free_heap = (int)ESP.getFreeHeap();
    m.diag_uptime_s  = (millis() / 5000) * 5;
    snprintf(m.diag_cookie_age,    sizeof(m.diag_cookie_age),    "—");
    snprintf(m.diag_claude_status, sizeof(m.diag_claude_status), "%s", statusStr(snap.claude.status));
    snprintf(m.diag_codex_status,  sizeof(m.diag_codex_status),  "%s", statusStr(snap.codex.status));
    snprintf(m.diag_codex_http,    sizeof(m.diag_codex_http),    "http:%d out:%u",
             snap.codex.last_http_status, (unsigned)snap.codex.last_fetch_outcome);
    snprintf(m.diag_codex_error,   sizeof(m.diag_codex_error),   "%s", snap.codex.last_error);
  }

  renderer.draw(m);
}

void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(kButtonPin, INPUT_PULLUP);
  settings.begin();
  renderer.begin();

  seedFromSecretsIfEmpty();
  serialRefreshWindow(2500);

  if (!settings.hasWifi()) { enterConfigMode(); return; }

  showBootMessage("CONNECTING", settings.wifiSsid().c_str());
  if (!ensureWifi(settings.wifiSsid(), settings.wifiPassword())) {
    showBootMessage("WIFI FAILED", "long-press BOOT for config");
    delay(5000);
    enterConfigMode();
  }

  configTzTime("UTC0", "pool.ntp.org", "time.google.com");
  MDNS.begin("claude-monitor");

  syncOnce();
  last_sync_ms   = millis();
  last_render_ms = millis();
}

void loop() {
  pollSerialRefresh(settings);
  if (serialRefreshActive()) {
    delay(10);
    return;
  }

  // Button: BOOT is active-low (INPUT_PULLUP).
  ButtonEvent ev = button_fsm.update(digitalRead(kButtonPin) == LOW, millis());
  ui_state.apply(ev);
  if (ui_state.consumeConfigRequest()) enterConfigMode();

  if (millis() - last_sync_ms >= kSyncIntervalMs) {
    last_sync_ms = millis();
    syncOnce();
  }
  if (millis() - last_render_ms >= kRenderIntervalMs) {
    last_render_ms = millis();
    renderOnce();
  }
  delay(5);
}
