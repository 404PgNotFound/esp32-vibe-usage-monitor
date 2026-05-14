#include <unity.h>
#include "button.h"

using usage::ButtonFSM;
using usage::ButtonEvent;

void test_no_press_yields_none(void) {
  ButtonFSM b;
  TEST_ASSERT_EQUAL(int(ButtonEvent::None), int(b.update(false, 1000)));
}

void test_short_press_fires_on_release(void) {
  ButtonFSM b;
  b.update(true, 1000);   // press
  b.update(true, 1100);   // still pressed
  TEST_ASSERT_EQUAL(int(ButtonEvent::ShortPress),
                    int(b.update(false, 1200))); // release
}

void test_long_press_fires_after_5s_held(void) {
  ButtonFSM b;
  b.update(true, 1000);
  b.update(true, 3000);
  TEST_ASSERT_EQUAL(int(ButtonEvent::LongPress),
                    int(b.update(true, 6001)));
  TEST_ASSERT_EQUAL(int(ButtonEvent::None),
                    int(b.update(false, 6200)));
}

void test_debounce_glitch_ignored(void) {
  ButtonFSM b;
  b.update(true, 1000);
  b.update(false, 1010);   // < 30 ms debounce
  b.update(true, 1020);
  TEST_ASSERT_EQUAL(int(ButtonEvent::ShortPress),
                    int(b.update(false, 1200)));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_no_press_yields_none);
  RUN_TEST(test_short_press_fires_on_release);
  RUN_TEST(test_long_press_fires_after_5s_held);
  RUN_TEST(test_debounce_glitch_ignored);
  return UNITY_END();
}
