#include "ui_runtime.hpp"
#include "wifi_ui_controller.hpp"

#include <cassert>
#include <deque>
#include <iostream>
#include <vector>

using namespace amir::boot_hub;

class FakeInput final : public IEncoderInput {
 public:
  bool poll(EncoderEvent& event) override {
    if (events.empty()) return false;
    event = events.front();
    events.pop_front();
    return true;
  }
  std::deque<EncoderEvent> events;
};

class FakeCommandHandler final : public IUiCommandHandler {
 public:
  void handle(const UiCommand& value) override { commands.push_back(value); }
  std::vector<UiCommand> commands;
};

class FakeDisplay final : public IUiDisplay {
 public:
  void present(const UiSnapshot& value) override { last = value; ++frames; }
  void presentWifi(const WifiUiSnapshot& value) override { wifi_last = value; ++wifi_frames; }
  UiSnapshot last;
  WifiUiSnapshot wifi_last;
  unsigned frames = 0;
  unsigned wifi_frames = 0;
};

class FakeWifiDriver final : public IWifiDriver {
 public:
  bool startScan() override { pending = true; return true; }
  WifiScanProgress pollScan(std::vector<WifiAccessPoint>& out) override {
    if (!pending) return WifiScanProgress::Idle;
    pending = false; out = {{"", -40, 1, true}, {"Guest", -55, 6, false}};
    return WifiScanProgress::Complete;
  }
  bool beginConnect(const std::string& value, const std::string&) override { ssid=value; online=true; return true; }
  bool disconnect() override { online=false; return true; }
  bool connected() const override { return online; }
  bool currentSsid(std::string& value) const override { value=ssid; return online; }
  bool localIp(std::string& value) const override { value=online?"192.168.4.20":""; return online; }
  bool pending=false, online=false; std::string ssid;
};

class NoopCredentialStore final : public IWifiCredentialStore {
 public:
  bool save(const std::string&, const std::string&) override { ++writes; return false; }
  bool load(const std::string&, std::string&) const override { return false; }
  bool erase(const std::string&) override { return false; }
  unsigned writes=0;
};

static ProjectInfo installed(const char* id, const char* name) {
  ProjectInfo p;
  p.id = id;
  p.name = name;
  p.version = "1.0";
  p.board = BoardVariant::Ospi;
  p.installed = true;
  p.launchable = true;
  p.status = "Ready";
  return p;
}

int main() {
  UiController ui(BoardVariant::Ospi);
  ui.setInstalledProjects({installed("radio", "AMIR EDITION")});
  FakeInput input;
  FakeDisplay display;
  UiRuntime runtime(ui, input, display);

  input.events.push_back({1, false, false});
  runtime.step(0);
  assert(display.frames == 1);
  assert(display.last.page == Page::Home);
  assert(display.last.selected == 1);

  runtime.step(10);
  assert(display.frames == 1);  // Idle loop iterations must not redraw the LCD.

  input.events.push_back({0, true, false});
  runtime.step(0);
  assert(display.last.page == Page::Catalog);

  input.events.push_back({-1, false, true});
  runtime.step(0);
  assert(display.last.page == Page::Home);

  ui.startAutoStartCountdown("radio", 2500);
  runtime.step(0);
  assert(display.last.countdown_ms == 2500);
  const auto frames_before_idle_tick = display.frames;
  runtime.step(300);
  assert(display.frames == frames_before_idle_tick);  // Same displayed second.
  runtime.step(1000);
  assert(display.last.countdown_ms == 1200);
  runtime.step(1200);
  assert(ui.takeCommand().kind == CommandKind::Launch);

  // A command is handed off once, after the UI has generated it, and is not
  // replayed on subsequent idle loop iterations.
  UiController command_ui(BoardVariant::Ospi);
  command_ui.setInstalledProjects({installed("radio", "AMIR EDITION")});
  FakeInput command_input;
  FakeDisplay command_display;
  FakeCommandHandler command_handler;
  UiRuntime command_runtime(command_ui, command_input, command_display,
                            nullptr, nullptr, &command_handler);
  command_ui.startAutoStartCountdown("radio", 10);
  command_runtime.step(10);
  assert(command_handler.commands.size() == 1);
  assert(command_handler.commands[0].kind == CommandKind::Launch);
  assert(command_handler.commands[0].project_id == "radio");
  command_runtime.step(10);
  assert(command_handler.commands.size() == 1);

  // Without a connected command service, consume the request and report
  // an explicit unavailable state instead of leaving it pending indefinitely.
  UiController unavailable_ui(BoardVariant::Ospi);
  unavailable_ui.setInstalledProjects({installed("radio", "AMIR EDITION")});
  FakeInput unavailable_input;
  FakeDisplay unavailable_display;
  UiRuntime unavailable_runtime(unavailable_ui, unavailable_input, unavailable_display);
  unavailable_ui.startAutoStartCountdown("radio", 10);
  unavailable_runtime.step(10);
  assert(unavailable_display.last.status ==
         "Action unavailable: boot services are not connected");
  unavailable_runtime.step(10);
  assert(unavailable_display.last.status ==
         "Action unavailable: boot services are not connected");

  UiController wifi_menu(BoardVariant::Ospi);
  FakeInput wifi_input; FakeDisplay wifi_display; FakeWifiDriver wifi_driver;
  NoopCredentialStore credentials; WifiService wifi_service(wifi_driver, credentials);
  WifiUiController wifi_ui;
  UiRuntime wifi_runtime(wifi_menu, wifi_input, wifi_display, &wifi_ui, &wifi_service);
  wifi_input.events.push_back({3, false, false}); wifi_runtime.step(0);
  wifi_input.events.push_back({0, true, false}); wifi_runtime.step(0);
  assert(wifi_menu.page() == Page::Wifi);
  assert(wifi_ui.snapshot().page == WifiUiPage::Networks); // Entry click is not replayed.
  assert(wifi_ui.snapshot().network_count == 1); // Hidden SSID is not selectable.
  assert(std::string(wifi_ui.snapshot().networks[0].data()).find("Guest") == 0);
  assert(wifi_display.wifi_frames == 1);
  wifi_input.events.push_back({0, true, false}); wifi_runtime.step(0);
  assert(wifi_ui.snapshot().page == WifiUiPage::Status);
  assert(wifi_ui.snapshot().state == WifiState::Connected);
  assert(std::string(wifi_ui.snapshot().ip_address.data()) == "192.168.4.20");
  assert(credentials.writes == 0); // Temporary connection never stores credentials.
  wifi_input.events.push_back({0, false, true}); wifi_runtime.step(0);
  assert(wifi_menu.page() == Page::Home);
  assert(wifi_display.last.page == Page::Home);

  std::cout << "BOOT HUB UI runtime tests passed\n";
}
