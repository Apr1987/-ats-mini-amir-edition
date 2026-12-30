#include "ui_display_renderer.hpp"

#include <cassert>
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

using namespace amir::boot_hub;

class RecordingCanvas final : public IUiCanvas {
 public:
  std::uint16_t width() const override { return 320; }
  std::uint16_t height() const override { return 170; }
  void fill(UiColor c) override { background = c; }
  void fillRect(int, int, int, int, UiColor c) override { fills.push_back(c); }
  void drawLine(int, int, int, int, UiColor) override { ++lines; }
  void drawText(int, int, int, int, const char* text, UiTextAlign align, UiColor) override {
    texts.emplace_back(text);
    aligns.push_back(align);
  }
  UiColor background = UiColor::Text;
  int lines = 0;
  std::vector<UiColor> fills;
  std::vector<std::string> texts;
  std::vector<UiTextAlign> aligns;
};

int main() {
  RecordingCanvas canvas;
  UiDisplayRenderer renderer(canvas, Locale::English);
  UiSnapshot s;
  s.page = Page::Home;
  s.title = "AMIR BOOT HUB";
  s.rows = {"Installed Projects", "Online Catalog", "Storage Manager", "Wi-Fi",
            "Backup & Restore", "Settings", "Recovery"};
  s.selected = 2;
  s.status = "Ready";
  renderer.render(s);
  assert(canvas.background == UiColor::Background);
  assert(canvas.texts.size() >= 3);
  assert(canvas.texts.front() == "AMIR BOOT HUB");
  assert(canvas.texts[1] == "Installed Projects");
  assert(canvas.texts[3] == "Storage Manager");
  assert(canvas.aligns.front() == UiTextAlign::Left);
  assert(canvas.lines == 2);

  canvas.texts.clear();
  s.page = Page::Catalog;
  s.rows = {"Project 8", "Project 9", "Project 10", "Project 11", "Project 12"};
  s.first_row = 8;
  s.total_rows = 40;
  s.selected = 12;
  renderer.render(s);
  assert(canvas.texts.size() == 7);
  assert(canvas.texts[5] == "Project 12");

  canvas.texts.clear();
  s.page = Page::Home;
  s.first_row = 0;
  s.total_rows = 7;
  s.rows = {"Installed Projects", "Online Catalog", "Storage Manager", "Wi-Fi",
            "Backup & Restore", "Settings", "Recovery"};
  s.selected = 2;
  canvas.aligns.clear();
  renderer.setLocale(Locale::Persian);
  renderer.render(s);
  assert(canvas.texts.front() != "AMIR BOOT HUB");
  assert(canvas.texts[1] != "Installed Projects");
  assert(canvas.aligns.front() == UiTextAlign::Right);
  assert(canvas.texts.front().size() > 0);

  canvas.texts.clear(); canvas.aligns.clear();
  WifiUiSnapshot wifi;
  wifi.page = WifiUiPage::Password;
  std::snprintf(wifi.password_mask.data(), wifi.password_mask.size(), "***");
  wifi.keyboard_selected = 32;
  for (auto& key : wifi.keyboard_keys) key = "a";
  renderer.renderWifi(wifi);
  assert(canvas.texts.size() >= 35);
  assert(canvas.aligns.front() == UiTextAlign::Right);

  renderer.setLocale(Locale::English);
  canvas.texts.clear();
  wifi.page = WifiUiPage::Networks;
  wifi.network_count = 5;
  wifi.first_network = 2;
  std::snprintf(wifi.networks[0].data(), wifi.networks[0].size(), "network-2");
  std::snprintf(wifi.networks[1].data(), wifi.networks[1].size(), "network-3");
  std::snprintf(wifi.networks[2].data(), wifi.networks[2].size(), "network-4");
  std::snprintf(wifi.networks[3].data(), wifi.networks[3].size(), "network-5");
  std::snprintf(wifi.networks[4].data(), wifi.networks[4].size(), "network-6");
  wifi.selected = 6;
  renderer.renderWifi(wifi);
  assert(canvas.texts.size() == 7);
  assert(canvas.texts[1] == "network-2");
  assert(canvas.texts[5] == "network-6");

  canvas.texts.clear();
  wifi.page = WifiUiPage::Status;
  std::snprintf(wifi.selected_ssid.data(), wifi.selected_ssid.size(), "OfficeWiFi");
  wifi.state = WifiState::Connected;
  std::snprintf(wifi.ip_address.data(), wifi.ip_address.size(), "192.168.1.20");
  renderer.renderWifi(wifi);
  bool found_network = false, found_ip = false;
  for (const auto& text : canvas.texts) {
    if (text.find("OfficeWiFi") != std::string::npos) found_network = true;
    if (text.find("192.168.1.20") != std::string::npos) found_ip = true;
  }
  assert(found_network && found_ip);

  std::cout << "BOOT HUB display renderer tests passed\n";
}
