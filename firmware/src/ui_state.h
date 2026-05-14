#pragma once
#include <stdint.h>
#include "button.h"

namespace usage {

enum class Screen : uint8_t { Summary = 0, ClaudeDetail, CodexDetail, Diagnostics };

class UiState {
 public:
  Screen screen() const { return screen_; }
  void apply(ButtonEvent ev);
  bool consumeConfigRequest();  // one-shot

 private:
  Screen screen_ = Screen::Summary;
  bool   config_requested_ = false;
};

}  // namespace usage
