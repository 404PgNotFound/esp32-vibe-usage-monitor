#include <Arduino.h>
#include <TFT_eSPI.h>
#include "snapshot.h"
#include "ui_format.h"
#include "ui_render.h"
#include "settings.h"
#include "config_portal.h"

using namespace usage;

static TFT_eSPI tft;
static Renderer renderer(tft);
static Settings settings;

void setup() {
  Serial.begin(115200);
  delay(500);
  settings.begin();
  renderer.begin();

  // Boot-time dispatch. Config mode if no WiFi creds or no cookies.
  // (Long-press-BOOT-to-config is wired in Task 14.)
  if (!settings.hasWifi() || (!settings.hasClaude() && !settings.hasCodex())) {
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setFreeFont(&FreeSansBold12pt7b);
    tft.setTextDatum(TL_DATUM);
    tft.drawString("CONFIG MODE", 30, 60);
    tft.setFreeFont(&FreeSans9pt7b);
    tft.drawString("Join WiFi:", 30, 110);
    tft.drawString("claude-monitor-XXXX", 30, 134);
    tft.drawString("(open, no password)", 30, 158);
    tft.drawString("then open any URL in", 30, 190);
    tft.drawString("your browser.", 30, 214);
    runConfigPortal(settings);  // never returns
  }

  // Otherwise normal mode (Task 14 wires the WiFi + sync + render loop).
  Serial.printf("[boot] normal mode  ssid=%s  claude=%d  codex=%d\n",
                settings.wifiSsid().c_str(),
                (int)settings.hasClaude(), (int)settings.hasCodex());
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setFreeFont(&FreeSans9pt7b);
  tft.drawString("normal mode (Task 14 pending)", 8, 100);
}

void loop() { delay(1000); }
