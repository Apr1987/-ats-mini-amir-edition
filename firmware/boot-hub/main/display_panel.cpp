#include "display_panel.hpp"
namespace amir::boot_hub {
namespace {
constexpr std::uint32_t kOriginalSt7789 = 0x8181B3;
constexpr std::uint32_t kHighGammaSt7789 = 0x858552;
constexpr std::uint32_t kMirroredGc9307 = 0x009307;
}
DisplayPanelProfile detectDisplayPanel(std::uint32_t id) {
  switch (id & 0x00FFFFFFu) {
    case kOriginalSt7789: return {DisplayController::St7789, true, false, false};
    case kHighGammaSt7789: return {DisplayController::St7789, true, true, false};
    case kMirroredGc9307: return {DisplayController::Gc9307, true, false, true};
    default:
      return {DisplayController::St7789, false, false, false};
  }
}
}  // namespace amir::boot_hub
