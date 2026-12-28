#pragma once

#include "Display.h"
#include "ui_display_renderer.hpp"

namespace amir::boot_hub {

// Thin, allocation-free bridge from the platform-neutral UI renderer to the
// existing ATS Mini LovyanGFX display configuration.
class LovyanGfxUiCanvas final : public IUiCanvas {
 public:
  explicit LovyanGfxUiCanvas(LGFX& display) : display_(display) {}

  std::uint16_t width() const override;
  std::uint16_t height() const override;
  void fill(UiColor color) override;
  void fillRect(int x, int y, int width, int height, UiColor color) override;
  void drawLine(int x1, int y1, int x2, int y2, UiColor color) override;
  void drawText(int x, int y, int width, int height, const char* utf8,
                UiTextAlign align, UiColor color) override;

 private:
  static std::uint16_t color565(UiColor color);
  LGFX& display_;
};

}  // namespace amir::boot_hub
