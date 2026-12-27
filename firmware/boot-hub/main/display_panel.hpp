#pragma once
#include <cstdint>
namespace amir::boot_hub {
enum class DisplayController : std::uint8_t { St7789, Gc9307 };
struct DisplayPanelProfile {
  DisplayController controller = DisplayController::St7789;
  bool known_id = false;
  bool high_gamma = false;
  bool mirrored_variant = false;
};
DisplayPanelProfile detectDisplayPanel(std::uint32_t normalized_id);
}  // namespace amir::boot_hub
