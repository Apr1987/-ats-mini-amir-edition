#include "lovyan_gfx_ui_canvas.hpp"

#include <algorithm>
#include <cstdint>

#include "PersianArabicFont.h"

namespace amir::boot_hub {
namespace {

bool containsPersianPresentationForms(const char* text) {
  if (text == nullptr) return false;
  // PersianText::shape() emits Arabic presentation-form code points in the
  // U+FB50..U+FEFF range, encoded as three-byte UTF-8 beginning with 0xEF.
  for (const auto* p = reinterpret_cast<const std::uint8_t*>(text); *p; ++p) {
    if (*p == 0xEF) return true;
  }
  return false;
}

}  // namespace

std::uint16_t LovyanGfxUiCanvas::width() const {
  return static_cast<std::uint16_t>(display_.width());
}

std::uint16_t LovyanGfxUiCanvas::height() const {
  return static_cast<std::uint16_t>(display_.height());
}

std::uint16_t LovyanGfxUiCanvas::color565(UiColor color) {
  switch (color) {
    case UiColor::Background: return 0x0841;  // deep navy
    case UiColor::Surface: return 0x18E3;
    case UiColor::Selected: return 0x2D7F;
    case UiColor::Text: return 0xFFFF;
    case UiColor::Muted: return 0x9CF3;
    case UiColor::Accent: return 0x07FF;
  }
  return 0xFFFF;
}

void LovyanGfxUiCanvas::fill(UiColor color) {
  display_.fillScreen(color565(color));
}

void LovyanGfxUiCanvas::fillRect(int x, int y, int width, int height,
                                 UiColor color) {
  if (width <= 0 || height <= 0) return;
  display_.fillRect(x, y, width, height, color565(color));
}

void LovyanGfxUiCanvas::drawLine(int x1, int y1, int x2, int y2,
                                 UiColor color) {
  display_.drawLine(x1, y1, x2, y2, color565(color));
}

void LovyanGfxUiCanvas::drawText(int x, int y, int width, int height,
                                 const char* utf8, UiTextAlign align,
                                 UiColor color) {
  if (utf8 == nullptr || width <= 0 || height <= 0) return;

  const bool persian = containsPersianPresentationForms(utf8);
  const lgfx::IFont* font = persian
      ? persianArabicFont()
      : &lgfx::fonts::Font2;

  const std::uint8_t datum = align == UiTextAlign::Right
      ? 2U
      : (align == UiTextAlign::Center ? 1U : 0U);
  const int anchor_x = align == UiTextAlign::Right
      ? x + width
      : (align == UiTextAlign::Center ? x + width / 2 : x);
  constexpr int kFontHeight = 16;
  const int anchor_y = y + std::max(0, (height - kFontHeight) / 2);

  display_.setClipRect(x, y, width, height);
  display_.setTextDatum(datum);
  display_.setTextColor(color565(color));
  display_.drawString(utf8, anchor_x, anchor_y, font);
  display_.clearClipRect();
}

}  // namespace amir::boot_hub
