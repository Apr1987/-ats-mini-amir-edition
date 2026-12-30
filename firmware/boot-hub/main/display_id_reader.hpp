#pragma once

#include <cstdint>

namespace amir::boot_hub {

enum class DisplayProbeStatus : std::uint8_t {
  Ok,
  GpioConfigurationFailed,
  GpioDirectionFailed,
  GpioWriteFailed,
};

struct DisplayProbeResult {
  DisplayProbeStatus status = DisplayProbeStatus::GpioConfigurationFailed;
  std::uint32_t id = 0;
  bool valid() const { return status == DisplayProbeStatus::Ok; }
};

// Reads only the panel RDDID register. It does not initialize LCD_CAM,
// issue panel setup commands, enable the backlight, or touch flash.
DisplayProbeResult probeDisplayId();

}  // namespace amir::boot_hub
