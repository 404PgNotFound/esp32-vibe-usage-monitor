#include "ui_state.h"

namespace usage {

void UiState::apply(ButtonEvent ev) {
  switch (ev) {
    case ButtonEvent::ShortPress:
      screen_ = static_cast<Screen>((static_cast<uint8_t>(screen_) + 1) % 4);
      break;
    case ButtonEvent::LongPress:
      config_requested_ = true;
      break;
    case ButtonEvent::None:
      break;
  }
}

bool UiState::consumeConfigRequest() {
  bool r = config_requested_;
  config_requested_ = false;
  return r;
}

}  // namespace usage
