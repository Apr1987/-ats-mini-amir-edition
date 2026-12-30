#pragma once
#include <cstddef>
#include <cstdint>

namespace amir::boot_hub {
enum class DisplayController : std::uint8_t { St7789, Gc9307 };
struct DisplayPanelProfile {
  DisplayController controller = DisplayController::St7789;
  bool known_id = false;
  bool high_gamma = false;
  bool mirrored_variant = false;
};
struct PanelInitCommand {
  std::uint8_t command;
  std::uint8_t payload_size;
  std::uint16_t delay_ms;
  std::uint8_t payload[14];
};
struct PanelInitSequence {
  const PanelInitCommand* commands;
  std::size_t count;
};
// Converts the three RDDID response bytes into the normalized 24-bit ID.
constexpr std::uint32_t composeDisplayId(std::uint8_t first,
                                         std::uint8_t second,
                                         std::uint8_t third) {
  return (static_cast<std::uint32_t>(first) << 16U) |
         (static_cast<std::uint32_t>(second) << 8U) |
         static_cast<std::uint32_t>(third);
}
DisplayPanelProfile detectDisplayPanel(std::uint32_t normalized_id);
PanelInitSequence panelInitSequence(DisplayPanelProfile profile);
}  // namespace amir::boot_hub
