#include "display_panel.hpp"
#include <cassert>
#include <iostream>
using namespace amir::boot_hub;
int main() {
  const auto original = detectDisplayPanel(0x8181B3);
  assert(original.controller == DisplayController::St7789 && original.known_id);
  assert(!original.high_gamma && !original.mirrored_variant);
  const auto high_gamma = detectDisplayPanel(0xFF858552);
  assert(high_gamma.controller == DisplayController::St7789 && high_gamma.known_id);
  assert(high_gamma.high_gamma);
  const auto mirrored = detectDisplayPanel(0x009307);
  assert(mirrored.controller == DisplayController::Gc9307 && mirrored.known_id);
  assert(mirrored.mirrored_variant);
  const auto unknown = detectDisplayPanel(0);
  assert(unknown.controller == DisplayController::St7789 && !unknown.known_id);
  assert(!unknown.high_gamma);
  std::cout << "BOOT HUB display panel detection tests passed\n";
}
