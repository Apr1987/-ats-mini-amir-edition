#pragma once
#include <cstdint>
namespace amir::boot_hub {
constexpr int parallelDataPinLevel(std::uint8_t value, unsigned data_pin_index) {
  return (value >> data_pin_index) & 0x01U;
}
// LovyanGFX ESP32-S3 _read_bytes() samples D0 first, shifting it
// into the returned byte's most-significant position.
constexpr std::uint8_t parallelDataPinsToByte(std::uint8_t d0_to_d7_levels) {
  std::uint8_t value = 0;
  for (unsigned pin = 0; pin < 8; ++pin) {
    value = static_cast<std::uint8_t>(
        (value << 1U) | ((d0_to_d7_levels >> pin) & 0x01U));
  }
  return value;
}
}  // namespace amir::boot_hub
