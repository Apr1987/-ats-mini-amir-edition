#include "wifi_ui_controller.hpp"

#include <cassert>
#include <iostream>

using namespace amir::boot_hub;

int main() {
  WifiUiController ui;
  ui.open();
  assert(ui.consumeDirty());
  assert(!ui.consumeDirty());
  auto cmd = ui.takeCommand();
  assert(cmd.kind == WifiUiCommandKind::Scan);
  ui.setScanResult({}, true);
  assert(std::string(ui.snapshot().status.data()) == "No networks found");
  ui.shortPress();
  cmd = ui.takeCommand();
  assert(cmd.kind == WifiUiCommandKind::Scan);

  std::vector<WifiAccessPoint> aps = {
      {"weak-open", -82, 11, false},
      {"secure", -48, 1, true},
      {"medium", -65, 6, false},
  };
  ui.setScanResult(aps, true);
  auto view = ui.snapshot();
  assert(view.page == WifiUiPage::Networks);
  assert(view.network_count == 3);
  assert(std::string(view.networks[0].data()).find("secure") == 0);

  ui.shortPress();
  view = ui.snapshot();
  assert(view.page == WifiUiPage::Password);
  assert(std::string(view.selected_ssid.data()) == "secure");
  ui.rotate(1);
  assert(ui.consumeDirty());
  ui.shortPress();
  assert(ui.consumeDirty());
  assert(std::string(ui.snapshot().password_mask.data()) == "*");
  ui.rotate(31);  // From key 1 to the explicit Accept action (index 32).
  ui.shortPress();
  assert(std::string(ui.snapshot().status.data()) == "Password must be 8-63 bytes");
  assert(ui.snapshot().keyboard_selected == 32);

  ui.rotate(1);   // Explicit Cancel action (index 33).
  ui.shortPress();
  assert(ui.snapshot().page == WifiUiPage::Networks);
  ui.rotate(1);
  ui.shortPress();
  cmd = ui.takeCommand();
  assert(cmd.kind == WifiUiCommandKind::Connect);
  assert(cmd.ssid == "medium");
  assert(cmd.password.empty());

  ui.setConnectionStatus(WifiState::Connected, "192.168.1.20");
  view = ui.snapshot();
  assert(view.page == WifiUiPage::Status);
  assert(std::string(view.ip_address.data()) == "192.168.1.20");
  assert(std::string(view.selected_ssid.data()) == "medium");
  ui.shortPress();
  cmd = ui.takeCommand();
  assert(cmd.kind == WifiUiCommandKind::Disconnect);

  // A failed/disconnected status must allow returning to the retained
  // network list so another AP can be selected without exiting Wi-Fi.
  ui.setConnectionStatus(WifiState::Error);
  ui.shortPress();
  assert(ui.snapshot().page == WifiUiPage::Networks);
  assert(ui.snapshot().network_count == 3);

  ui.open();
  assert(ui.takeCommand().kind == WifiUiCommandKind::Scan);
  ui.setScanResult(aps, true);
  assert(std::string(ui.snapshot().selected_ssid.data()) == "secure");

  std::cout << "BOOT HUB Wi-Fi UI tests passed\n";
}
