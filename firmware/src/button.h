#pragma once
#include <stdint.h>

namespace usage {

enum class ButtonEvent : uint8_t { None, ShortPress, LongPress };

class ButtonFSM {
 public:
  // pressed: current debounced read of the button (true = down)
  // now_ms:  monotonic time in milliseconds
  ButtonEvent update(bool pressed, uint32_t now_ms);

 private:
  bool     down_ = false;
  uint32_t down_at_ = 0;
  uint32_t last_change_ = 0;
  bool     long_fired_ = false;

  static constexpr uint32_t kDebounceMs = 30;
  static constexpr uint32_t kLongMs     = 5000;
};

}  // namespace usage
