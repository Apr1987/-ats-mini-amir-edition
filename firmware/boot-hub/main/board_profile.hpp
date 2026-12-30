#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#if defined(AMIR_BOARD_OSPI) && defined(AMIR_BOARD_QSPI)
#error "Select exactly one ATS Mini board profile."
#elif !defined(AMIR_BOARD_OSPI) && !defined(AMIR_BOARD_QSPI)
#error "Define AMIR_BOARD_OSPI or AMIR_BOARD_QSPI."
#endif

namespace amir::boot_hub::board {

inline constexpr std::uint16_t display_width = 320;
inline constexpr std::uint16_t display_height = 170;
inline constexpr std::uint16_t panel_native_width = 170;
inline constexpr std::uint16_t panel_x_offset = 35;
inline constexpr std::uint32_t lcd_write_frequency_hz = 20'000'000;

// ATS Mini V4 parallel 8-bit LCD bus, ST7789 / GC9307 panel family.
inline constexpr int lcd_wr = 8;
inline constexpr int lcd_rd = 9;
inline constexpr int lcd_rs = 7;
inline constexpr int lcd_cs = 6;
inline constexpr int lcd_reset = 5;
inline constexpr int lcd_backlight = 38;
inline constexpr std::array<int, 8> lcd_data_pins = {
    39, 40, 41, 42, 45, 46, 47, 48};

// Shared ATS Mini encoder pinout. Board profiles still remain separate
// because flash/PSRAM modes and firmware images are not interchangeable.
inline constexpr int encoder_a = 2;
inline constexpr int encoder_b = 1;
inline constexpr int encoder_button = 21;

// ATS Mini V4 receiver/audio power controls from the documented pinout.
inline constexpr int radio_power_enable = 15;  // SI4732 LDO: active high
inline constexpr int audio_mute = 3;           // Hardware mute: active high
inline constexpr int audio_amp_enable = 10;    // Audio amplifier: active high

constexpr bool gpioAssignmentsAreUnique() {
  constexpr std::array<int, 20> pins = {
      lcd_wr, lcd_rd, lcd_rs, lcd_cs, lcd_reset, lcd_backlight,
      lcd_data_pins[0], lcd_data_pins[1], lcd_data_pins[2],
      lcd_data_pins[3], lcd_data_pins[4], lcd_data_pins[5],
      lcd_data_pins[6], lcd_data_pins[7],
      encoder_a, encoder_b, encoder_button,
      radio_power_enable, audio_mute, audio_amp_enable};
  for (std::size_t i = 0; i < pins.size(); ++i) {
    if (pins[i] < 0 || pins[i] > 48) return false;
    for (std::size_t j = i + 1; j < pins.size(); ++j) {
      if (pins[i] == pins[j]) return false;
    }
  }
  return true;
}

static_assert(gpioAssignmentsAreUnique(),
              "ATS Mini display and encoder GPIO assignments must be unique.");

}  // namespace amir::boot_hub::board
