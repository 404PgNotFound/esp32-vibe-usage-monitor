#include "ui_format.h"
#include <stdio.h>
#include <string.h>

namespace usage {

void formatHumanDuration(int64_t seconds, char* out, size_t out_size) {
  if (seconds < 0) seconds = 0;
  int64_t h = seconds / 3600;
  int64_t m = (seconds % 3600) / 60;
  int64_t s = seconds % 60;
  if (h > 0) snprintf(out, out_size, "%lldh %02lldm", (long long)h, (long long)m);
  else if (m > 0) snprintf(out, out_size, "%lldm %02llds", (long long)m, (long long)s);
  else snprintf(out, out_size, "%llds", (long long)s);
}

DotColor dotFor(const SourceState& s, int64_t now_unix) {
  switch (s.status) {
    case Status::NEVER_SYNCED: return DotColor::Gray;
    case Status::STALE_AUTH:   return DotColor::Orange;
    case Status::BLOCKED_BY_CLOUDFLARE:
    case Status::UNREACHABLE:  return DotColor::Red;
    case Status::OK:
      return (now_unix - s.last_success_at) <= 90 ? DotColor::Green
                                                   : DotColor::Yellow;
  }
  return DotColor::Gray;
}

static int pctOf(const Window& w) {
  if (!w.present) return -1;
  return w.utilization_percent > 100 ? 100 : (int)w.utilization_percent;
}

static void fillResets(const Window& w, int64_t now,
                       char* out, size_t out_n) {
  if (w.present && w.resets_at > 0) {
    formatHumanDuration(w.resets_at - now, out, out_n);
  } else {
    snprintf(out, out_n, "\xe2\x80\x94");  // em dash UTF-8
  }
}

RenderModel formatRender(const UsageSnapshot& s, Screen screen, int64_t now_unix) {
  RenderModel m{};
  m.screen = screen;
  m.claude_dot = dotFor(s.claude, now_unix);
  m.codex_dot  = dotFor(s.codex, now_unix);

  m.claude_present     = s.claude.session.present;
  m.claude_session_pct = pctOf(s.claude.session);
  m.claude_weekly_pct  = pctOf(s.claude.weekly);
  fillResets(s.claude.session, now_unix,
             m.claude_resets_in, sizeof(m.claude_resets_in));
  fillResets(s.claude.weekly, now_unix,
             m.claude_weekly_resets_in, sizeof(m.claude_weekly_resets_in));

  m.codex_present     = s.codex.session.present;
  m.codex_session_pct = pctOf(s.codex.session);
  m.codex_weekly_pct  = pctOf(s.codex.weekly);
  fillResets(s.codex.session, now_unix,
             m.codex_resets_in, sizeof(m.codex_resets_in));
  fillResets(s.codex.weekly, now_unix,
             m.codex_weekly_resets_in, sizeof(m.codex_weekly_resets_in));

  int64_t newest = s.claude.last_success_at > s.codex.last_success_at
                   ? s.claude.last_success_at : s.codex.last_success_at;
  if (newest == 0) {
    snprintf(m.footer, sizeof(m.footer), "never synced");
  } else {
    char age[16];
    formatHumanDuration(now_unix - newest, age, sizeof(age));
    snprintf(m.footer, sizeof(m.footer), "updated %s ago", age);
  }
  return m;
}

}  // namespace usage
