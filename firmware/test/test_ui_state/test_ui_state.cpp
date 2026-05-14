#include <unity.h>
#include "ui_state.h"
#include "button.h"

using usage::UiState;
using usage::Screen;
using usage::ButtonEvent;

void test_starts_on_summary(void) {
  UiState s;
  TEST_ASSERT_EQUAL(int(Screen::Summary), int(s.screen()));
  TEST_ASSERT_FALSE(s.consumeConfigRequest());
}

void test_short_press_cycles_screens(void) {
  UiState s;
  s.apply(ButtonEvent::ShortPress);
  TEST_ASSERT_EQUAL(int(Screen::ClaudeDetail), int(s.screen()));
  s.apply(ButtonEvent::ShortPress);
  TEST_ASSERT_EQUAL(int(Screen::CodexDetail), int(s.screen()));
  s.apply(ButtonEvent::ShortPress);
  TEST_ASSERT_EQUAL(int(Screen::Diagnostics), int(s.screen()));
  s.apply(ButtonEvent::ShortPress);
  TEST_ASSERT_EQUAL(int(Screen::Summary), int(s.screen()));  // wraps
}

void test_long_press_requests_config(void) {
  UiState s;
  s.apply(ButtonEvent::LongPress);
  TEST_ASSERT_TRUE(s.consumeConfigRequest());
  TEST_ASSERT_FALSE(s.consumeConfigRequest());  // one-shot
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_starts_on_summary);
  RUN_TEST(test_short_press_cycles_screens);
  RUN_TEST(test_long_press_requests_config);
  return UNITY_END();
}
