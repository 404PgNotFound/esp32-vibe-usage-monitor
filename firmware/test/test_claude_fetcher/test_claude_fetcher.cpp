#include <unity.h>
#include <string.h>
#include "claude_fetcher.h"

using namespace usage;

// Real shape captured 2026-05-13. Mirrors firmware/test/fixtures/claude_usage.json
// (Z vs +00:00 are both ISO 8601 UTC — parser must accept both.)
static const char* kSample = R"({
  "five_hour": {"utilization": 16.0, "resets_at": "2026-05-14T05:20:00.416745+00:00"},
  "seven_day": {"utilization": 14.0, "resets_at": "2026-05-18T04:00:00.416763+00:00"},
  "seven_day_sonnet": {"utilization": 4.0, "resets_at": "2026-05-18T04:00:00.416770+00:00"}
})";

void test_parses_five_hour(void) {
  SourceState st;
  TEST_ASSERT_TRUE(parseClaudeJson(kSample, st));
  TEST_ASSERT_TRUE(st.session.present);
  TEST_ASSERT_EQUAL_UINT8(16, st.session.utilization_percent);
  // 2026-05-14T05:20:00 UTC = unix 1778736000
  TEST_ASSERT_EQUAL_INT64(1778736000, st.session.resets_at);
}

void test_parses_seven_day(void) {
  SourceState st;
  TEST_ASSERT_TRUE(parseClaudeJson(kSample, st));
  TEST_ASSERT_TRUE(st.weekly.present);
  TEST_ASSERT_EQUAL_UINT8(14, st.weekly.utilization_percent);
  TEST_ASSERT_EQUAL_INT64(1779076800, st.weekly.resets_at);  // 2026-05-18T04:00:00Z
}

void test_handles_z_suffix(void) {
  // Some endpoints use "Z" instead of "+00:00" — both must work.
  const char* j = R"({
    "five_hour": {"utilization": 50.0, "resets_at": "2026-01-01T00:00:00Z"}
  })";
  SourceState st;
  TEST_ASSERT_TRUE(parseClaudeJson(j, st));
  TEST_ASSERT_EQUAL_UINT8(50, st.session.utilization_percent);
  // 2026-01-01T00:00:00Z = unix 1767225600
  TEST_ASSERT_EQUAL_INT64(1767225600, st.session.resets_at);
}

void test_missing_weekly_absent(void) {
  const char* j = R"({"five_hour":{"utilization":1.0,"resets_at":"2026-01-01T00:00:00Z"}})";
  SourceState st;
  TEST_ASSERT_TRUE(parseClaudeJson(j, st));
  TEST_ASSERT_TRUE(st.session.present);
  TEST_ASSERT_FALSE(st.weekly.present);
}

void test_null_weekly_absent(void) {
  // Real responses have null sub-windows like "seven_day_oauth_apps":null —
  // ensure the parser tolerates null at the seven_day path too.
  const char* j = R"({
    "five_hour": {"utilization": 1.0, "resets_at": "2026-01-01T00:00:00Z"},
    "seven_day": null
  })";
  SourceState st;
  TEST_ASSERT_TRUE(parseClaudeJson(j, st));
  TEST_ASSERT_FALSE(st.weekly.present);
}

void test_rounds_fractional_utilization(void) {
  // The API returns floats like 16.0; the struct stores uint8.
  const char* j = R"({"five_hour":{"utilization":16.7,"resets_at":"2026-01-01T00:00:00Z"}})";
  SourceState st;
  TEST_ASSERT_TRUE(parseClaudeJson(j, st));
  TEST_ASSERT_EQUAL_UINT8(17, st.session.utilization_percent);  // round-half-up
}

void test_garbage_returns_false(void) {
  SourceState st;
  TEST_ASSERT_FALSE(parseClaudeJson("<html>...</html>", st));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_parses_five_hour);
  RUN_TEST(test_parses_seven_day);
  RUN_TEST(test_handles_z_suffix);
  RUN_TEST(test_missing_weekly_absent);
  RUN_TEST(test_null_weekly_absent);
  RUN_TEST(test_rounds_fractional_utilization);
  RUN_TEST(test_garbage_returns_false);
  return UNITY_END();
}
