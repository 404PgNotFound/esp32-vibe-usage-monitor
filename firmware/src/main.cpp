#include <Arduino.h>
#include <TFT_eSPI.h>
#include <string.h>
#include "snapshot.h"
#include "ui_format.h"
#include "ui_render.h"

using namespace usage;

static TFT_eSPI tft;
static Renderer renderer(tft);

static UsageSnapshot fixture() {
  UsageSnapshot s;
  s.claude.status                      = Status::OK;
  s.claude.last_success_at             = 100;
  s.claude.session.utilization_percent = 16;
  s.claude.session.resets_at           = 100 + 4320;
  s.claude.session.present             = true;
  s.claude.weekly.utilization_percent  = 14;
  s.claude.weekly.resets_at            = 100 + 432000;
  s.claude.weekly.present              = true;
  s.codex.status                       = Status::OK;
  s.codex.last_success_at              = 100;
  s.codex.session.utilization_percent  = 28;
  s.codex.session.resets_at            = 100 + 11000;
  s.codex.session.present              = true;
  s.codex.weekly.utilization_percent   = 14;
  s.codex.weekly.resets_at             = 100 + 432000;
  s.codex.weekly.present               = true;
  return s;
}

static void fillFixture(RenderModel& m) {
  strncpy(m.clock, "14:32", sizeof(m.clock));
  m.wifi_rssi = -45;
  strncpy(m.diag_ssid,          "BelleTheCat_IOT", sizeof(m.diag_ssid));
  strncpy(m.diag_ip,            "192.168.100.211", sizeof(m.diag_ip));
  m.diag_free_heap = 192000;
  m.diag_uptime_s  = 42;
  strncpy(m.diag_cookie_age,    "5m 12s", sizeof(m.diag_cookie_age));
  strncpy(m.diag_claude_status, "ok",     sizeof(m.diag_claude_status));
  strncpy(m.diag_codex_status,  "ok",     sizeof(m.diag_codex_status));
}

static const Screen kCycle[] = {
  Screen::Summary, Screen::ClaudeDetail, Screen::CodexDetail, Screen::Diagnostics,
};
static const char* kLabel[] = {"Summary", "ClaudeDetail", "CodexDetail", "Diagnostics"};

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("[boot] ui_render smoke test — auto-cycling screens");
  renderer.begin();
}

void loop() {
  for (int i = 0; i < 4; ++i) {
    Serial.printf("[render] %s\n", kLabel[i]);
    RenderModel m = formatRender(fixture(), kCycle[i], 130);
    fillFixture(m);
    renderer.draw(m);
    delay(3000);
  }
}
