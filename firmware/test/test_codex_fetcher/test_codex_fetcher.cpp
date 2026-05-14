#include <unity.h>
#include <string.h>
#include "codex_fetcher.h"

using namespace usage;

static const char* kUsageSample = R"({
  "plan_type": "prolite",
  "rate_limit": {
    "primary_window":   {"used_percent": 0,  "reset_at": 1778738837},
    "secondary_window": {"used_percent": 14, "reset_at": 1779151590}
  }
})";

void test_parses_primary_window(void) {
  SourceState st;
  TEST_ASSERT_TRUE(parseCodexUsage(kUsageSample, st));
  TEST_ASSERT_TRUE(st.session.present);
  TEST_ASSERT_EQUAL_UINT8(0, st.session.utilization_percent);
  TEST_ASSERT_EQUAL_INT64(1778738837, st.session.resets_at);
}

void test_parses_secondary_window(void) {
  SourceState st;
  TEST_ASSERT_TRUE(parseCodexUsage(kUsageSample, st));
  TEST_ASSERT_TRUE(st.weekly.present);
  TEST_ASSERT_EQUAL_UINT8(14, st.weekly.utilization_percent);
  TEST_ASSERT_EQUAL_INT64(1779151590, st.weekly.resets_at);
}

void test_secondary_window_missing(void) {
  const char* j = R"({"rate_limit":{"primary_window":{"used_percent":5,"reset_at":1700000000}}})";
  SourceState st;
  TEST_ASSERT_TRUE(parseCodexUsage(j, st));
  TEST_ASSERT_TRUE(st.session.present);
  TEST_ASSERT_FALSE(st.weekly.present);
}

void test_no_rate_limit_returns_false(void) {
  const char* j = R"({"plan_type":"prolite"})";
  SourceState st;
  TEST_ASSERT_FALSE(parseCodexUsage(j, st));
}

void test_garbage_returns_false(void) {
  SourceState st;
  TEST_ASSERT_FALSE(parseCodexUsage("not json", st));
}

void test_clamps_above_100(void) {
  const char* j = R"({"rate_limit":{"primary_window":{"used_percent":127,"reset_at":1}}})";
  SourceState st;
  TEST_ASSERT_TRUE(parseCodexUsage(j, st));
  TEST_ASSERT_EQUAL_UINT8(100, st.session.utilization_percent);
}

void test_extracts_bearer_from_auth(void) {
  const char* j = R"({"user":{"id":"user-x"},"expires":"2026-06-01","accessToken":"eyJabc.def.ghi"})";
  char buf[128] = {0};
  TEST_ASSERT_TRUE(parseCodexAuthSession(j, buf, sizeof(buf)));
  TEST_ASSERT_EQUAL_STRING("eyJabc.def.ghi", buf);
}

void test_missing_accessToken_returns_false(void) {
  const char* j = R"({"user":{"id":"u"}})";
  char buf[64] = {0};
  TEST_ASSERT_FALSE(parseCodexAuthSession(j, buf, sizeof(buf)));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_parses_primary_window);
  RUN_TEST(test_parses_secondary_window);
  RUN_TEST(test_secondary_window_missing);
  RUN_TEST(test_no_rate_limit_returns_false);
  RUN_TEST(test_garbage_returns_false);
  RUN_TEST(test_clamps_above_100);
  RUN_TEST(test_extracts_bearer_from_auth);
  RUN_TEST(test_missing_accessToken_returns_false);
  return UNITY_END();
}
