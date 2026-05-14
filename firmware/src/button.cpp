#include "button.h"

namespace usage {

ButtonEvent ButtonFSM::update(bool pressed, uint32_t now_ms) {
  // Debounce: ignore changes within kDebounceMs of last_change_.
  if (pressed != down_) {
    if (now_ms - last_change_ < kDebounceMs) {
      return ButtonEvent::None;
    }
    last_change_ = now_ms;
    if (pressed) {
      down_ = true;
      down_at_ = now_ms;
      long_fired_ = false;
      return ButtonEvent::None;
    } else {
      down_ = false;
      if (long_fired_) {
        return ButtonEvent::None;
      }
      return ButtonEvent::ShortPress;
    }
  }
  if (down_ && !long_fired_ && now_ms - down_at_ >= kLongMs) {
    long_fired_ = true;
    return ButtonEvent::LongPress;
  }
  return ButtonEvent::None;
}

}  // namespace usage
