#pragma once
#include "ui_format.h"

class TFT_eSPI;

namespace usage {

class Renderer {
 public:
  explicit Renderer(TFT_eSPI& tft) : tft_(tft) {}
  void begin();
  void draw(const RenderModel& m);

 private:
  TFT_eSPI& tft_;
  void drawTopBar(const RenderModel& m);
  void drawSummary(const RenderModel& m);
  void drawClaudeDetail(const RenderModel& m);
  void drawCodexDetail(const RenderModel& m);
  void drawDiagnostics(const RenderModel& m);
  void drawBar(int x, int y, int w, int h, int pct, uint16_t color);
  void drawDot(int x, int y, DotColor c);
};

}  // namespace usage
