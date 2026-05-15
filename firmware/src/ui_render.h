#pragma once
#include "ui_format.h"
#include <TFT_eSPI.h>

namespace usage {

class Renderer {
 public:
  explicit Renderer(TFT_eSPI& tft) : tft_(tft) {}
  void begin();
  void draw(const RenderModel& m);

 private:
  TFT_eSPI& tft_;
  RenderModel prev_{};
  bool have_prev_ = false;
};

}  // namespace usage
