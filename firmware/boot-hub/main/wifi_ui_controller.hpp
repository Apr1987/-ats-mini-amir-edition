#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "keyboard_controller.hpp"
#include "wifi_service.hpp"

namespace amir::boot_hub {

enum class WifiUiPage { Closed, Networks, Password, Status };
enum class WifiUiCommandKind { None, Scan, Connect, Disconnect };

struct WifiUiCommand {
  WifiUiCommandKind kind = WifiUiCommandKind::None;
  std::string ssid;
  std::string password;
};

struct WifiUiSnapshot {
  static constexpr std::size_t kVisibleNetworks = 5;
  static constexpr std::size_t kNetworkTextBytes = 64;
  WifiUiPage page = WifiUiPage::Closed;
  std::array<std::array<char, kNetworkTextBytes>, kVisibleNetworks> networks{};
  std::size_t network_count = 0;
  std::size_t first_network = 0;
  std::size_t selected = 0;
  std::array<char, 33> selected_ssid{};
  std::array<char, 64> password_mask{};
  WifiState state = WifiState::Disconnected;
  std::array<char, 16> ip_address{};
  std::array<char, 64> status{};
  std::array<const char*, 32> keyboard_keys{};
  std::size_t keyboard_selected = 0;
  KeyboardLayout keyboard_layout = KeyboardLayout::EnglishLower;
};

class WifiUiController {
 public:
  WifiUiController();
  void open();
  WifiUiPage page() const { return page_; }
  // Advances Wi-Fi service state and applies pending UI commands without blocking.
  void tick(WifiService& service, std::uint32_t elapsed_ms);
  void close();
  void rotate(int detents);
  void shortPress();
  void longPress();
  void acceptPassword();
  void cancelPassword();
  void setScanResult(const std::vector<WifiAccessPoint>& networks, bool success);
  void setConnectionStatus(WifiState state, const std::string& ip = {});
  WifiUiSnapshot snapshot() const;
  bool consumeDirty();
  WifiUiCommand takeCommand();

 private:
  WifiUiPage page_ = WifiUiPage::Closed;
  std::vector<WifiAccessPoint> networks_;
  std::vector<WifiAccessPoint> scan_results_;  // Reused scratch buffer; avoid per-tick allocation.
  std::size_t selected_ = 0;
  std::string pending_ssid_;
  std::string active_ssid_;
  TextEditor password_{63, true};
  KeyboardController keyboard_{password_};
  WifiState state_ = WifiState::Disconnected;
  std::string ip_address_;
  std::string status_ = "Closed";
  WifiUiCommand command_;
  bool dirty_ = true;

  void requestConnect(const std::string& ssid, const std::string& password);
};

}  // namespace amir::boot_hub
