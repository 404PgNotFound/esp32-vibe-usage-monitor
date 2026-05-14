#include "ui_render.h"
#include <TFT_eSPI.h>
// FreeSans9pt7b / FreeSansBold12pt7b are pulled in transitively by TFT_eSPI.h
// via Fonts/GFXFF/gfxfont.h when LOAD_GFXFF=1.
#include <stdio.h>

namespace usage {

// Landscape 320 wide x 240 tall, USB cable on the left.
static constexpr int W = 320;
static constexpr int H = 240;

static uint16_t colorOf(DotColor c) {
  switch (c) {
    case DotColor::Gray:   return TFT_DARKGREY;
    case DotColor::Green:  return TFT_GREEN;
    case DotColor::Yellow: return TFT_YELLOW;
    case DotColor::Orange: return TFT_ORANGE;
    case DotColor::Red:    return TFT_RED;
  }
  return TFT_WHITE;
}

void Renderer::begin() {
  tft_.init();
  tft_.setRotation(1);              // landscape, USB on left
  tft_.fillScreen(TFT_BLACK);
  tft_.setTextColor(TFT_WHITE, TFT_BLACK);
}

void Renderer::drawDot(int x, int y, DotColor c) {
  tft_.fillCircle(x, y, 6, colorOf(c));
}

void Renderer::drawBar(int x, int y, int w, int h, int pct, uint16_t color) {
  tft_.drawRect(x, y, w, h, TFT_WHITE);
  int fill = pct < 0 ? 0 : (pct > 100 ? 100 : pct);
  int fw = (w - 2) * fill / 100;
  tft_.fillRect(x + 1, y + 1, fw, h - 2, color);
  tft_.fillRect(x + 1 + fw, y + 1, (w - 2) - fw, h - 2, TFT_BLACK);
}

void Renderer::drawTopBar(const RenderModel& m) {
  tft_.fillRect(0, 0, W, 22, TFT_BLACK);
  drawDot(12, 11, m.claude_dot);
  drawDot(30, 11, m.codex_dot);
  tft_.setFreeFont(&FreeSans9pt7b);
  tft_.setTextDatum(TR_DATUM);
  tft_.drawString(m.clock, W - 8, 4);
  tft_.setTextDatum(TL_DATUM);
}

static void pctLabel(char* out, size_t n, int pct) {
  if (pct < 0) snprintf(out, n, "—");
  else         snprintf(out, n, "%d%%", pct);
}

void Renderer::drawSummary(const RenderModel& m) {
  tft_.setFreeFont(&FreeSans9pt7b);
  tft_.setTextDatum(TL_DATUM);

  // Two stacked panels, each 95 px tall, plus 22 px header + 22 px footer.
  int y = 28;
  tft_.fillRect(0, y, W, 95, TFT_BLACK);
  tft_.drawString("CLAUDE", 8, y);
  if (m.claude_present) {
    char pct[8]; pctLabel(pct, sizeof(pct), m.claude_session_pct);
    tft_.setTextDatum(TR_DATUM);
    tft_.drawString(pct, W - 8, y);
    tft_.setTextDatum(TL_DATUM);
    drawBar(8, y + 22, W - 16, 18, m.claude_session_pct, TFT_GREEN);
    tft_.drawString("resets in", 8, y + 50);
    tft_.drawString(m.claude_resets_in, 100, y + 50);
  } else {
    tft_.drawString("(no data)", 8, y + 30);
  }

  y = 128;
  tft_.fillRect(0, y, W, 95, TFT_BLACK);
  tft_.drawString("CODEX", 8, y);
  if (m.codex_present) {
    char pct[8]; pctLabel(pct, sizeof(pct), m.codex_session_pct);
    tft_.setTextDatum(TR_DATUM);
    tft_.drawString(pct, W - 8, y);
    tft_.setTextDatum(TL_DATUM);
    drawBar(8, y + 22, W - 16, 18, m.codex_session_pct, TFT_CYAN);
    tft_.drawString("resets in", 8, y + 50);
    tft_.drawString(m.codex_resets_in, 100, y + 50);
  } else {
    tft_.drawString("(no data)", 8, y + 30);
  }

  tft_.fillRect(0, H - 18, W, 18, TFT_BLACK);
  tft_.setTextColor(TFT_DARKGREY, TFT_BLACK);
  tft_.drawString(m.footer, 8, H - 16);
  tft_.setTextColor(TFT_WHITE, TFT_BLACK);
}

static void drawDetail(TFT_eSPI& tft, const char* title,
                       bool present,
                       int session_pct, const char* session_resets,
                       int weekly_pct,  const char* weekly_resets,
                       uint16_t session_color, uint16_t weekly_color) {
  tft.fillRect(0, 22, W, H - 22, TFT_BLACK);
  tft.setFreeFont(&FreeSansBold12pt7b);
  tft.setTextDatum(TL_DATUM);
  tft.drawString(title, 8, 28);
  tft.setFreeFont(&FreeSans9pt7b);
  if (!present) {
    tft.drawString("(no data)", 8, 80);
    return;
  }
  char pct[8];

  // Session
  tft.drawString("Session", 8, 64);
  pctLabel(pct, sizeof(pct), session_pct);
  tft.setTextDatum(TR_DATUM);
  tft.drawString(pct, W - 8, 64);
  tft.setTextDatum(TL_DATUM);
  tft.drawRect(8, 86, W - 16, 18, TFT_WHITE);
  int fill = session_pct < 0 ? 0 : (session_pct > 100 ? 100 : session_pct);
  int barw = W - 18;
  tft.fillRect(9, 87, barw * fill / 100, 16, session_color);
  tft.fillRect(9 + barw * fill / 100, 87, barw - barw * fill / 100, 16, TFT_BLACK);
  tft.drawString("resets in", 8, 110);
  tft.drawString(session_resets, 100, 110);

  // Weekly
  if (weekly_pct >= 0) {
    tft.drawString("Weekly", 8, 148);
    pctLabel(pct, sizeof(pct), weekly_pct);
    tft.setTextDatum(TR_DATUM);
    tft.drawString(pct, W - 8, 148);
    tft.setTextDatum(TL_DATUM);
    tft.drawRect(8, 170, W - 16, 18, TFT_WHITE);
    fill = weekly_pct < 0 ? 0 : (weekly_pct > 100 ? 100 : weekly_pct);
    tft.fillRect(9, 171, barw * fill / 100, 16, weekly_color);
    tft.fillRect(9 + barw * fill / 100, 171, barw - barw * fill / 100, 16, TFT_BLACK);
    tft.drawString("resets in", 8, 194);
    tft.drawString(weekly_resets, 100, 194);
  }
}

void Renderer::drawClaudeDetail(const RenderModel& m) {
  drawDetail(tft_, "CLAUDE",
             m.claude_present,
             m.claude_session_pct, m.claude_resets_in,
             m.claude_weekly_pct,  m.claude_weekly_resets_in,
             TFT_GREEN, TFT_BLUE);
}

void Renderer::drawCodexDetail(const RenderModel& m) {
  drawDetail(tft_, "CODEX",
             m.codex_present,
             m.codex_session_pct, m.codex_resets_in,
             m.codex_weekly_pct,  m.codex_weekly_resets_in,
             TFT_CYAN, TFT_BLUE);
}

void Renderer::drawDiagnostics(const RenderModel& m) {
  tft_.fillRect(0, 22, W, H - 22, TFT_BLACK);
  tft_.setFreeFont(&FreeSansBold12pt7b);
  tft_.setTextDatum(TL_DATUM);
  tft_.drawString("DIAGNOSTICS", 8, 28);
  tft_.setFreeFont(&FreeSans9pt7b);
  // Two columns, four lines each — 320 px is plenty.
  int yL = 64, yR = 64;
  char line[80];
  snprintf(line, sizeof(line), "ssid:   %s", m.diag_ssid);  tft_.drawString(line, 8,   yL); yL += 22;
  snprintf(line, sizeof(line), "ip:     %s", m.diag_ip);    tft_.drawString(line, 8,   yL); yL += 22;
  snprintf(line, sizeof(line), "rssi:   %d dBm", m.wifi_rssi); tft_.drawString(line, 8, yL); yL += 22;
  snprintf(line, sizeof(line), "heap:   %d B", m.diag_free_heap); tft_.drawString(line, 8, yL); yL += 22;

  snprintf(line, sizeof(line), "uptime: %us", (unsigned)m.diag_uptime_s); tft_.drawString(line, 170, yR); yR += 22;
  snprintf(line, sizeof(line), "claude: %s", m.diag_claude_status);       tft_.drawString(line, 170, yR); yR += 22;
  snprintf(line, sizeof(line), "codex:  %s", m.diag_codex_status);        tft_.drawString(line, 170, yR); yR += 22;
  snprintf(line, sizeof(line), "cookies: %s", m.diag_cookie_age);         tft_.drawString(line, 170, yR);
}

void Renderer::draw(const RenderModel& m) {
  drawTopBar(m);
  switch (m.screen) {
    case Screen::Summary:      drawSummary(m); break;
    case Screen::ClaudeDetail: drawClaudeDetail(m); break;
    case Screen::CodexDetail:  drawCodexDetail(m); break;
    case Screen::Diagnostics:  drawDiagnostics(m); break;
  }
}

}  // namespace usage
