#include <unity.h>
#include <string.h>
#include "snapshot.h"
#include "ui_format.h"

using namespace usage;

static UsageSnapshot makeSnap() {
  UsageSnapshot s;
  s.claude.status = Status::OK;
  s.claude.last_success_at = 1747166000;
  s.claude.session = { /*pct*/ 16, /*resets*/ 1747170000, /*present*/ true };
  s.claude.weekly  = { /*pct*/ 14, /*resets*/ 1747400000, /*present*/ true };
  s.codex.status = Status::OK;
  s.codex.last_success_at = 1747166000;
  s.codex.session = { /*pct*/ 28, /*resets*/ 1747180000, /*present*/ true };
  s.codex.weekly  = { /*pct*/ 14, /*resets*/ 1747400000, /*present*/ true };
  return s;
}

void test_summary_percents(void) {
  RenderModel m = formatRender(makeSnap(), Screen::Summary, 1747166030);
  TEST_ASSERT_EQUAL_INT(16, m.claude_session_pct);
  TEST_ASSERT_EQUAL_INT(14, m.claude_weekly_pct);
  TEST_ASSERT_EQUAL_INT(28, m.codex_session_pct);
  TEST_ASSERT_EQUAL_INT(14, m.codex_weekly_pct);
  TEST_ASSERT_TRUE(strstr(m.footer, "30s") != nullptr);
}

void test_status_dot_colors(void) {
  UsageSnapshot s = makeSnap();
  s.claude.status = Status::STALE_AUTH;
  s.codex.status  = Status::BLOCKED_BY_CLOUDFLARE;
  RenderModel m = formatRender(s, Screen::Summary, 1747166030);
  TEST_ASSERT_EQUAL(int(DotColor::Orange), int(m.claude_dot));
  TEST_ASSERT_EQUAL(int(DotColor::Red),    int(m.codex_dot));
}

void test_drifting_after_90s(void) {
  UsageSnapshot s = makeSnap();
  RenderModel m = formatRender(s, Screen::Summary, 1747166100);
  TEST_ASSERT_EQUAL(int(DotColor::Yellow), int(m.claude_dot));
}

void test_resets_in_human(void) {
  // resets_at = now + 4350s = 1h 12m 30s
  RenderModel m = formatRender(makeSnap(), Screen::Summary, 1747165650);
  TEST_ASSERT_TRUE(strstr(m.claude_resets_in, "1h 12m") != nullptr);
}

void test_absent_window(void) {
  UsageSnapshot s;  // all defaults — nothing present
  RenderModel m = formatRender(s, Screen::Summary, 1747166030);
  TEST_ASSERT_EQUAL_INT(-1, m.claude_session_pct);
  TEST_ASSERT_FALSE(m.claude_present);
  TEST_ASSERT_EQUAL_STRING("never synced", m.footer);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_summary_percents);
  RUN_TEST(test_status_dot_colors);
  RUN_TEST(test_drifting_after_90s);
  RUN_TEST(test_resets_in_human);
  RUN_TEST(test_absent_window);
  return UNITY_END();
}
