#include "ui_render.h"

#include <stdio.h>
#include <string.h>

namespace usage {

// Landscape 320 wide x 240 tall, USB cable on the left.
static constexpr int W = 320;
static constexpr int H = 240;
static constexpr uint16_t C_BG      = 0x0841;
static constexpr uint16_t C_PANEL   = 0x18C3;
static constexpr uint16_t C_PANEL_2 = 0x2104;
static constexpr uint16_t C_LINE    = 0x39E7;
static constexpr uint16_t C_TEXT    = TFT_WHITE;
static constexpr uint16_t C_MUTED   = 0x9CD3;
static constexpr uint16_t C_CLAUDE  = 0x47E8;
static constexpr uint16_t C_CODEX   = 0x07BF;
static constexpr uint16_t C_WEEKLY  = 0x7B7F;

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

static void pctLabel(char* out, size_t n, int pct) {
  if (pct < 0) snprintf(out, n, "-");
  else         snprintf(out, n, "%d%%", pct);
}

template <typename G>
static void drawDotOn(G& g, int x, int y, DotColor c) {
  g.fillCircle(x, y, 5, colorOf(c));
}

template <typename G>
static void drawBarOn(G& g, int x, int y, int w, int h, int pct,
                      uint16_t color, uint16_t bg) {
  int fill = pct < 0 ? 0 : (pct > 100 ? 100 : pct);
  int fw = (w - 4) * fill / 100;
  g.fillRoundRect(x, y, w, h, 4, bg);
  g.drawRoundRect(x, y, w, h, 4, C_LINE);
  if (fw > 0) g.fillRoundRect(x + 2, y + 2, fw, h - 4, 3, color);
}

template <typename G>
static void drawTopBarOn(G& g, const RenderModel& m) {
  g.fillRect(0, 0, W, 26, C_BG);
  drawDotOn(g, 12, 13, m.claude_dot);
  drawDotOn(g, 27, 13, m.codex_dot);
  g.setTextColor(C_MUTED, C_BG);
  g.setFreeFont(&FreeSans9pt7b);
  g.setTextDatum(TL_DATUM);
  g.drawString("Claude / Codex", 42, 5);
  g.setTextDatum(TR_DATUM);
  g.setTextColor(C_TEXT, C_BG);
  g.drawString(m.clock, W - 8, 5);
  g.setTextDatum(TL_DATUM);
  g.drawFastHLine(0, 25, W, C_LINE);
}

template <typename G>
static void drawSummaryOn(G& g, const RenderModel& m) {
  g.setFreeFont(&FreeSans9pt7b);
  g.setTextDatum(TL_DATUM);
  g.fillRect(0, 26, W, H - 26, C_BG);

  int y = 33;
  g.fillRoundRect(8, y, W - 16, 82, 6, C_PANEL);
  g.setTextColor(C_MUTED, C_PANEL);
  g.drawString("CLAUDE", 20, y + 10);
  if (m.claude_present) {
    char pct[8];
    pctLabel(pct, sizeof(pct), m.claude_session_pct);
    g.setFreeFont(&FreeSansBold12pt7b);
    g.setTextColor(C_TEXT, C_PANEL);
    g.setTextDatum(TR_DATUM);
    g.drawString(pct, W - 22, y + 7);
    g.setTextDatum(TL_DATUM);
    g.setFreeFont(&FreeSans9pt7b);
    drawBarOn(g, 20, y + 40, W - 40, 18, m.claude_session_pct, C_CLAUDE, C_PANEL);
    g.setTextColor(C_MUTED, C_PANEL);
    g.drawString("resets", 20, y + 62);
    g.setTextColor(C_TEXT, C_PANEL);
    g.drawString(m.claude_resets_in, 88, y + 62);
  } else {
    g.setTextColor(C_MUTED, C_PANEL);
    g.drawString("waiting for data", 20, y + 44);
  }

  y = 123;
  g.fillRoundRect(8, y, W - 16, 82, 6, C_PANEL_2);
  g.setTextColor(C_MUTED, C_PANEL_2);
  g.drawString("CODEX", 20, y + 10);
  if (m.codex_present) {
    char pct[8];
    pctLabel(pct, sizeof(pct), m.codex_session_pct);
    g.setFreeFont(&FreeSansBold12pt7b);
    g.setTextColor(C_TEXT, C_PANEL_2);
    g.setTextDatum(TR_DATUM);
    g.drawString(pct, W - 22, y + 7);
    g.setTextDatum(TL_DATUM);
    g.setFreeFont(&FreeSans9pt7b);
    drawBarOn(g, 20, y + 40, W - 40, 18, m.codex_session_pct, C_CODEX, C_PANEL_2);
    g.setTextColor(C_MUTED, C_PANEL_2);
    g.drawString("resets", 20, y + 62);
    g.setTextColor(C_TEXT, C_PANEL_2);
    g.drawString(m.codex_resets_in, 88, y + 62);
  } else {
    g.setTextColor(C_MUTED, C_PANEL_2);
    g.drawString("waiting for data", 20, y + 44);
  }

  g.fillRect(0, H - 24, W, 24, C_BG);
  g.setTextColor(C_MUTED, C_BG);
  g.drawString(m.footer, 10, H - 19);
  g.setTextColor(C_TEXT, C_BG);
}

template <typename G>
static void drawDetailOn(G& g, const char* title,
                         bool present,
                         int session_pct, const char* session_resets,
                         int weekly_pct, const char* weekly_resets,
                         uint16_t session_color, uint16_t weekly_color) {
  (void)weekly_resets;
  g.fillRect(0, 26, W, H - 26, C_BG);
  g.setFreeFont(&FreeSansBold12pt7b);
  g.setTextDatum(TL_DATUM);
  g.setTextColor(C_TEXT, C_BG);
  g.drawString(title, 12, 36);
  g.setFreeFont(&FreeSans9pt7b);
  if (!present) {
    g.setTextColor(C_MUTED, C_BG);
    g.drawString("waiting for data", 12, 86);
    return;
  }

  char pct[8];
  int barw = W - 40;
  int fill = session_pct < 0 ? 0 : (session_pct > 100 ? 100 : session_pct);

  g.fillRoundRect(8, 68, W - 16, 64, 6, C_PANEL);
  g.setTextColor(C_MUTED, C_PANEL);
  g.drawString("Session", 20, 80);
  pctLabel(pct, sizeof(pct), session_pct);
  g.setTextDatum(TR_DATUM);
  g.setTextColor(C_TEXT, C_PANEL);
  g.drawString(pct, W - 20, 80);
  g.setTextDatum(TL_DATUM);
  drawBarOn(g, 20, 106, barw, 16, fill, session_color, C_PANEL);

  if (weekly_pct >= 0) {
    g.fillRoundRect(8, 145, W - 16, 64, 6, C_PANEL_2);
    g.setTextColor(C_MUTED, C_PANEL_2);
    g.drawString("Weekly", 20, 157);
    pctLabel(pct, sizeof(pct), weekly_pct);
    g.setTextDatum(TR_DATUM);
    g.setTextColor(C_TEXT, C_PANEL_2);
    g.drawString(pct, W - 20, 157);
    g.setTextDatum(TL_DATUM);
    fill = weekly_pct < 0 ? 0 : (weekly_pct > 100 ? 100 : weekly_pct);
    drawBarOn(g, 20, 183, barw, 16, fill, weekly_color, C_PANEL_2);
  }

  g.setTextColor(C_MUTED, C_BG);
  g.drawString("session reset", 14, 214);
  g.setTextColor(C_TEXT, C_BG);
  g.drawString(session_resets, 126, 214);
}

template <typename G>
static void drawDiagnosticsOn(G& g, const RenderModel& m) {
  g.fillRect(0, 26, W, H - 26, C_BG);
  g.setFreeFont(&FreeSansBold12pt7b);
  g.setTextDatum(TL_DATUM);
  g.setTextColor(C_TEXT, C_BG);
  g.drawString("DIAGNOSTICS", 10, 34);
  g.setFreeFont(&FreeSans9pt7b);
  g.fillRoundRect(8, 64, W - 16, 154, 6, C_PANEL);

  int yL = 76;
  int yR = 76;
  char line[80];
  g.setTextColor(C_TEXT, C_PANEL);
  snprintf(line, sizeof(line), "ssid %s", m.diag_ssid);
  g.drawString(line, 18, yL); yL += 20;
  snprintf(line, sizeof(line), "ip   %s", m.diag_ip);
  g.drawString(line, 18, yL); yL += 20;
  snprintf(line, sizeof(line), "rssi %d dBm", m.wifi_rssi);
  g.drawString(line, 18, yL); yL += 20;
  snprintf(line, sizeof(line), "heap %d B", m.diag_free_heap);
  g.drawString(line, 18, yL);

  snprintf(line, sizeof(line), "up %us", (unsigned)m.diag_uptime_s);
  g.drawString(line, 174, yR); yR += 20;
  snprintf(line, sizeof(line), "claude %s", m.diag_claude_status);
  g.drawString(line, 174, yR); yR += 20;
  snprintf(line, sizeof(line), "codex %s", m.diag_codex_status);
  g.drawString(line, 174, yR); yR += 20;
  snprintf(line, sizeof(line), "%s", m.diag_codex_http);
  g.drawString(line, 174, yR);

  snprintf(line, sizeof(line), "codex %s", m.diag_codex_http);
  g.drawString(line, 18, 164);
  snprintf(line, sizeof(line), "%.52s", m.diag_codex_error[0]
           ? m.diag_codex_error : "(no codex error)");
  g.drawString(line, 18, 190);
}

template <typename G>
static void drawFrameOn(G& g, const RenderModel& m) {
  g.fillRect(0, 0, W, H, C_BG);
  drawTopBarOn(g, m);
  switch (m.screen) {
    case Screen::Summary:
      drawSummaryOn(g, m);
      break;
    case Screen::ClaudeDetail:
      drawDetailOn(g, "CLAUDE",
                   m.claude_present,
                   m.claude_session_pct, m.claude_resets_in,
                   m.claude_weekly_pct, m.claude_weekly_resets_in,
                   C_CLAUDE, C_WEEKLY);
      break;
    case Screen::CodexDetail:
      drawDetailOn(g, "CODEX",
                   m.codex_present,
                   m.codex_session_pct, m.codex_resets_in,
                   m.codex_weekly_pct, m.codex_weekly_resets_in,
                   C_CODEX, C_WEEKLY);
      break;
    case Screen::Diagnostics:
      drawDiagnosticsOn(g, m);
      break;
  }
}

static bool sameTopBar(const RenderModel& a, const RenderModel& b) {
  return a.screen == b.screen &&
         a.claude_dot == b.claude_dot &&
         a.codex_dot == b.codex_dot &&
         strcmp(a.clock, b.clock) == 0;
}

static bool sameSummary(const RenderModel& a, const RenderModel& b) {
  return sameTopBar(a, b) &&
         a.claude_present == b.claude_present &&
         a.claude_session_pct == b.claude_session_pct &&
         strcmp(a.claude_resets_in, b.claude_resets_in) == 0 &&
         a.codex_present == b.codex_present &&
         a.codex_session_pct == b.codex_session_pct &&
         strcmp(a.codex_resets_in, b.codex_resets_in) == 0 &&
         strcmp(a.footer, b.footer) == 0;
}

static bool sameClaudeDetail(const RenderModel& a, const RenderModel& b) {
  return sameTopBar(a, b) &&
         a.claude_present == b.claude_present &&
         a.claude_session_pct == b.claude_session_pct &&
         strcmp(a.claude_resets_in, b.claude_resets_in) == 0 &&
         a.claude_weekly_pct == b.claude_weekly_pct &&
         strcmp(a.claude_weekly_resets_in, b.claude_weekly_resets_in) == 0;
}

static bool sameCodexDetail(const RenderModel& a, const RenderModel& b) {
  return sameTopBar(a, b) &&
         a.codex_present == b.codex_present &&
         a.codex_session_pct == b.codex_session_pct &&
         strcmp(a.codex_resets_in, b.codex_resets_in) == 0 &&
         a.codex_weekly_pct == b.codex_weekly_pct &&
         strcmp(a.codex_weekly_resets_in, b.codex_weekly_resets_in) == 0;
}

static bool sameDiagnostics(const RenderModel& a, const RenderModel& b) {
  return sameTopBar(a, b) &&
         strcmp(a.diag_ip, b.diag_ip) == 0 &&
         strcmp(a.diag_ssid, b.diag_ssid) == 0 &&
         a.diag_free_heap / 1024 == b.diag_free_heap / 1024 &&
         a.diag_uptime_s == b.diag_uptime_s &&
         strcmp(a.diag_claude_status, b.diag_claude_status) == 0 &&
         strcmp(a.diag_codex_status, b.diag_codex_status) == 0 &&
         strcmp(a.diag_codex_http, b.diag_codex_http) == 0 &&
         strcmp(a.diag_codex_error, b.diag_codex_error) == 0;
}

static bool sameVisibleFrame(const RenderModel& a, const RenderModel& b) {
  if (a.screen != b.screen) return false;
  switch (a.screen) {
    case Screen::Summary:      return sameSummary(a, b);
    case Screen::ClaudeDetail: return sameClaudeDetail(a, b);
    case Screen::CodexDetail:  return sameCodexDetail(a, b);
    case Screen::Diagnostics:  return sameDiagnostics(a, b);
  }
  return false;
}

static bool sameClaudeSummaryPanel(const RenderModel& a, const RenderModel& b) {
  return a.claude_present == b.claude_present &&
         a.claude_session_pct == b.claude_session_pct &&
         strcmp(a.claude_resets_in, b.claude_resets_in) == 0;
}

static bool sameCodexSummaryPanel(const RenderModel& a, const RenderModel& b) {
  return a.codex_present == b.codex_present &&
         a.codex_session_pct == b.codex_session_pct &&
         strcmp(a.codex_resets_in, b.codex_resets_in) == 0;
}

static void drawSummaryClaudePanel(TFT_eSPI& g, const RenderModel& m) {
  int y = 33;
  g.fillRoundRect(8, y, W - 16, 82, 6, C_PANEL);
  g.setFreeFont(&FreeSans9pt7b);
  g.setTextDatum(TL_DATUM);
  g.setTextColor(C_MUTED, C_PANEL);
  g.drawString("CLAUDE", 20, y + 10);
  if (!m.claude_present) {
    g.drawString("waiting for data", 20, y + 44);
    return;
  }
  char pct[8];
  pctLabel(pct, sizeof(pct), m.claude_session_pct);
  g.setFreeFont(&FreeSansBold12pt7b);
  g.setTextColor(C_TEXT, C_PANEL);
  g.setTextDatum(TR_DATUM);
  g.drawString(pct, W - 22, y + 7);
  g.setTextDatum(TL_DATUM);
  g.setFreeFont(&FreeSans9pt7b);
  drawBarOn(g, 20, y + 40, W - 40, 18, m.claude_session_pct, C_CLAUDE, C_PANEL);
  g.setTextColor(C_MUTED, C_PANEL);
  g.drawString("resets", 20, y + 62);
  g.setTextColor(C_TEXT, C_PANEL);
  g.drawString(m.claude_resets_in, 88, y + 62);
}

static void drawSummaryCodexPanel(TFT_eSPI& g, const RenderModel& m) {
  int y = 123;
  g.fillRoundRect(8, y, W - 16, 82, 6, C_PANEL_2);
  g.setFreeFont(&FreeSans9pt7b);
  g.setTextDatum(TL_DATUM);
  g.setTextColor(C_MUTED, C_PANEL_2);
  g.drawString("CODEX", 20, y + 10);
  if (!m.codex_present) {
    g.drawString("waiting for data", 20, y + 44);
    return;
  }
  char pct[8];
  pctLabel(pct, sizeof(pct), m.codex_session_pct);
  g.setFreeFont(&FreeSansBold12pt7b);
  g.setTextColor(C_TEXT, C_PANEL_2);
  g.setTextDatum(TR_DATUM);
  g.drawString(pct, W - 22, y + 7);
  g.setTextDatum(TL_DATUM);
  g.setFreeFont(&FreeSans9pt7b);
  drawBarOn(g, 20, y + 40, W - 40, 18, m.codex_session_pct, C_CODEX, C_PANEL_2);
  g.setTextColor(C_MUTED, C_PANEL_2);
  g.drawString("resets", 20, y + 62);
  g.setTextColor(C_TEXT, C_PANEL_2);
  g.drawString(m.codex_resets_in, 88, y + 62);
}

static void drawSummaryFooter(TFT_eSPI& g, const RenderModel& m) {
  g.setFreeFont(&FreeSans9pt7b);
  g.setTextDatum(TL_DATUM);
  g.fillRect(0, H - 24, W, 24, C_BG);
  g.setTextColor(C_MUTED, C_BG);
  g.drawString(m.footer, 10, H - 19);
}

static void updateSummaryDirect(TFT_eSPI& g, const RenderModel& prev,
                                const RenderModel& m) {
  if (!sameTopBar(prev, m)) drawTopBarOn(g, m);
  if (!sameClaudeSummaryPanel(prev, m)) drawSummaryClaudePanel(g, m);
  if (!sameCodexSummaryPanel(prev, m)) drawSummaryCodexPanel(g, m);
  if (strcmp(prev.footer, m.footer) != 0) drawSummaryFooter(g, m);
}

void Renderer::begin() {
  tft_.init();
  tft_.setRotation(1);
  tft_.fillScreen(C_BG);
  tft_.setTextColor(C_TEXT, C_BG);
  have_prev_ = false;
}

void Renderer::draw(const RenderModel& m) {
  if (have_prev_ && sameVisibleFrame(prev_, m)) return;

  if (!have_prev_ || prev_.screen != m.screen) {
    drawFrameOn(tft_, m);
  } else if (m.screen == Screen::Summary) {
    updateSummaryDirect(tft_, prev_, m);
  } else {
    drawFrameOn(tft_, m);
  }

  prev_ = m;
  have_prev_ = true;
}

}  // namespace usage
