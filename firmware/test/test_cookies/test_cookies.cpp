#include <unity.h>
#include <string>
#include "cookies.h"

using usage::CookieJar;

void test_parse_simple_pair(void) {
  CookieJar j;
  j.parseHeader("a=1; b=2");
  TEST_ASSERT_EQUAL_STRING("1", j.get("a").c_str());
  TEST_ASSERT_EQUAL_STRING("2", j.get("b").c_str());
}

void test_merge_set_cookie_overwrites(void) {
  CookieJar j;
  j.parseHeader("sess=old; other=keep");
  j.applySetCookie("sess=new; Path=/; HttpOnly");
  TEST_ASSERT_EQUAL_STRING("new", j.get("sess").c_str());
  TEST_ASSERT_EQUAL_STRING("keep", j.get("other").c_str());
}

void test_serialize_round_trip(void) {
  CookieJar j;
  j.parseHeader("a=1; b=2");
  std::string s = j.toHeader();
  TEST_ASSERT_TRUE(s.find("a=1") != std::string::npos);
  TEST_ASSERT_TRUE(s.find("b=2") != std::string::npos);
}

void test_empty_and_whitespace(void) {
  CookieJar j;
  j.parseHeader("");
  TEST_ASSERT_EQUAL_STRING("", j.get("a").c_str());
  j.parseHeader("  x = 7 ;  y= 8 ");
  TEST_ASSERT_EQUAL_STRING("7", j.get("x").c_str());
  TEST_ASSERT_EQUAL_STRING("8", j.get("y").c_str());
}

void test_set_cookie_with_attributes(void) {
  CookieJar j;
  j.applySetCookie("__cf_bm=abc; Path=/; Expires=Wed, 21 Oct 2026 07:28:00 GMT; HttpOnly; Secure");
  TEST_ASSERT_EQUAL_STRING("abc", j.get("__cf_bm").c_str());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_parse_simple_pair);
  RUN_TEST(test_merge_set_cookie_overwrites);
  RUN_TEST(test_serialize_round_trip);
  RUN_TEST(test_empty_and_whitespace);
  RUN_TEST(test_set_cookie_with_attributes);
  return UNITY_END();
}
