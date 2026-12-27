#pragma once

#include <cstdint>

#if defined(AMIR_BOARD_OSPI) && defined(AMIR_BOARD_QSPI)
#error "Select exactly one ATS Mini board profile."
#elif !defined(AMIR_BOARD_OSPI) && !defined(AMIR_BOARD_QSPI)
#error "Define AMIR_BOARD_OSPI or AMIR_BOARD_QSPI."
#endif

namespace amir::boot_hub::board {

inline constexpr std::uint16_t display_width = 320;
inline constexpr std::uint16_t display_height = 170;

// ATS Mini V4 parallel 8-bit LCD bus, ST7789 / GC9307 panel family.
inline constexpr int lcd_wr = 8;
inline constexpr int lcd_rd = 9;
inline constexpr int lcd_rs = 7;
inline constexpr int lcd_cs = 6;
inline constexpr int lcd_reset = 5;
inline constexpr int lcd_d0 = 39;
inline constexpr int lcd_d1 = 40;
inline constexpr int lcd_d2 = 41;
inline constexpr int lcd_d3 = 42;
inline constexpr int lcd_d4 = 45;
inline constexpr int lcd_d5 = 46;
inline constexpr int lcd_d6 = 47;
inline constexpr int lcd_d7 = 48;
inline constexpr int lcd_backlight = 38;

// Shared ATS Mini encoder pinout. Board profiles still remain separate
// because flash/PSRAM modes and firmware images are not interchangeable.
inline constexpr int encoder_a = 2;
inline constexpr int encoder_b = 1;
#if defined(AMIR_BOARD_OSPI)
inline constexpr int encoder_button = 21;
#else
inline constexpr int encoder_button = 21;
#endif

}  // namespace amir::boot_hub::board
