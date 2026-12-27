#ifndef PERSIAN_ARABIC_FONT_H
#define PERSIAN_ARABIC_FONT_H
#include <LovyanGFX.hpp>
#include <stdint.h>
extern const uint8_t u8g2_font_unifont_t_arabic[8897];
// LovyanGFX adapter for the bundled U8g2 Arabic glyph subset.
const lgfx::IFont *persianArabicFont();
#endif
