#pragma once
#include <stdint.h>
#include <stddef.h>
#include "snapshot.h"
#include "ui_state.h"

namespace usage {

enum class DotColor : uint8_t { Gray, Green, Yellow, Orange, Red };

struct RenderModel {
  Screen   screen;

  // Top bar
  DotColor claude_dot;
  DotColor codex_dot;
  char     clock[8];       // "HH:MM"
  int      wifi_rssi;

  // Claude panel
  bool     claude_present;
  int      claude_session_pct;             // 0..100, -1 if N/A
  char     claude_resets_in[24];           // "1h 12m"
  int      claude_weekly_pct;
  char     claude_weekly_resets_in[24];

  // Codex panel
  bool     codex_present;
  int      codex_session_pct;
  char     codex_resets_in[24];
  int      codex_weekly_pct;
  char     codex_weekly_resets_in[24];

  // Footer
  char     footer[40];                     // "updated 12s ago" or "never synced"

  // Diagnostics (filled when screen == Diagnostics)
  char     diag_ip[20];
  char     diag_ssid[32];
  int      diag_free_heap;
  uint32_t diag_uptime_s;
  char     diag_cookie_age[24];
  char     diag_claude_status[20];
  char     diag_codex_status[20];
  char     diag_codex_http[32];
  char     diag_codex_error[80];
};

RenderModel formatRender(const UsageSnapshot& s, Screen screen, int64_t now_unix);

void formatHumanDuration(int64_t seconds, char* out, size_t out_size);
DotColor dotFor(const SourceState& s, int64_t now_unix);

}  // namespace usage
