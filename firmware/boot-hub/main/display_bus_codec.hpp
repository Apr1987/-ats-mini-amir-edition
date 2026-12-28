#pragma once
#include <cstdint>
namespace amir::boot_hub {
// Board pin arrays are ordered D0..D7. Keep GPIO level mapping explicit so
// parallel-bus bytes are never accidentally bit-reversed.
constexpr int parallelDataPinLevel(std::uint8_t value, unsigned data_pin_index) {
  return (value >> data_pin_index) & 0x01U;
}
constexpr std::uint8_t parallelDataPinsToByte(std::uint8_t d0_to_d7_levels) {
  return d0_to_d7_levels;
}
}  // namespace amir::boot_hub
