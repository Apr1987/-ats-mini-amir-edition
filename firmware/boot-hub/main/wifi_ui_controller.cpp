#include "wifi_ui_controller.hpp"

#include <algorithm>
#include <cstdio>
#include <utility>

namespace amir::boot_hub {

WifiUiController::WifiUiController() = default;

void WifiUiController::open() {
  page_ = WifiUiPage::Networks;
  selected_ = 0;
  networks_.clear();
  status_ = "Scanning networks";
  command_ = {WifiUiCommandKind::Scan, {}, {}};
  dirty_ = true;
}


void WifiUiController::tick(WifiService& service, std::uint32_t elapsed_ms) {
  service.tick(elapsed_ms);

  const WifiUiCommand command = takeCommand();
  switch (command.kind) {
    case WifiUiCommandKind::Scan:
      if (!service.startScan()) setScanResult({}, false);
      break;
    case WifiUiCommandKind::Connect:
      if (!service.connectTemporary(command.ssid, command.password)) {
        setConnectionStatus(WifiState::Error);
      } else {
        setConnectionStatus(service.state());
      }
      break;
    case WifiUiCommandKind::Disconnect:
      service.disconnect();
      active_ssid_.clear();
      setConnectionStatus(service.state());
      break;
    case WifiUiCommandKind::None:
      break;
  }

  if (page_ == WifiUiPage::Networks) {
    scan_results_.clear();
    const WifiScanProgress progress = service.pollScan(scan_results_);
    if (progress == WifiScanProgress::Complete) setScanResult(scan_results_, true);
    else if (progress == WifiScanProgress::Failed) setScanResult({}, false);
  } else if (page_ == WifiUiPage::Status) {
    const WifiState current = service.refresh();
    std::string ip;
    if (current == WifiState::Connected) service.ipAddress(ip);
    if (current != state_ || ip != ip_address_)
      setConnectionStatus(current, ip);
  }
}

void WifiUiController::close() {
  page_ = WifiUiPage::Closed;
  pending_ssid_.clear();
  password_.clear();
  status_ = "Closed";
  dirty_ = true;
}

void WifiUiController::rotate(int detents) {
  if (detents == 0) return;
  if (page_ == WifiUiPage::Password) {
    keyboard_.rotate(detents, keyboard_.keyCount() + 2);
    dirty_ = true;
    return;
  }
  if (page_ != WifiUiPage::Networks || networks_.empty()) return;
  const auto count = static_cast<long long>(networks_.size());
  auto next = (static_cast<long long>(selected_) + detents) % count;
  if (next < 0) next += count;
  selected_ = static_cast<std::size_t>(next);
  dirty_ = true;
}

void WifiUiController::shortPress() {
  dirty_ = true;
  if (page_ == WifiUiPage::Networks) {
    if (networks_.empty()) {
      status_ = "Scanning networks";
      command_ = {WifiUiCommandKind::Scan, {}, {}};
      return;
    }
    if (selected_ >= networks_.size()) return;
    const auto& ap = networks_[selected_];
    if (ap.secured) {
      pending_ssid_ = ap.ssid;
      password_.clear();
      keyboard_.selectLayout(KeyboardLayout::EnglishLower);
      page_ = WifiUiPage::Password;
      status_ = "Enter Wi-Fi password";
    } else {
      requestConnect(ap.ssid, {});
    }
  } else if (page_ == WifiUiPage::Password) {
    const std::size_t selected = keyboard_.selectedIndex();
    if (selected == keyboard_.keyCount()) acceptPassword();
    else if (selected == keyboard_.keyCount() + 1) cancelPassword();
    else keyboard_.press();
  } else if (page_ == WifiUiPage::Status) {
    if (state_ == WifiState::Connected) {
      command_ = {WifiUiCommandKind::Disconnect, {}, {}};
      status_ = "Disconnect requested";
    } else if (state_ == WifiState::Error ||
               state_ == WifiState::Disconnected) {
      page_ = WifiUiPage::Networks;
      selected_ = 0;
      status_ = networks_.empty() ? "No networks found" : "Select a network";
    }
  }
}

void WifiUiController::longPress() {
  if (page_ == WifiUiPage::Password) {
    keyboard_.longPress();
    dirty_ = true;
  } else if (page_ == WifiUiPage::Networks || page_ == WifiUiPage::Status) {
    close();
  }
}

void WifiUiController::acceptPassword() {
  dirty_ = true;
  if (page_ != WifiUiPage::Password) return;
  if (password_.byteLength() < 8 || password_.byteLength() > 63) {
    status_ = "Password must be 8-63 bytes";
    return;
  }
  requestConnect(pending_ssid_, password_.text());
  password_.clear();
  pending_ssid_.clear();
}

void WifiUiController::cancelPassword() {
  dirty_ = true;
  if (page_ != WifiUiPage::Password) return;
  password_.clear();
  pending_ssid_.clear();
  page_ = WifiUiPage::Networks;
  status_ = "Password entry cancelled";
}

void WifiUiController::setScanResult(const std::vector<WifiAccessPoint>& networks,
                                     bool success) {
  if (page_ != WifiUiPage::Networks) return;
  networks_.clear();
  networks_.reserve(networks.size());
  for (const auto& ap : networks) {
    if (!ap.ssid.empty()) networks_.push_back(ap);  // Hidden SSIDs are not selectable yet.
  }
  std::stable_sort(networks_.begin(), networks_.end(),
                   [](const WifiAccessPoint& a, const WifiAccessPoint& b) {
                     return a.rssi > b.rssi;
                   });
  selected_ = 0;
  status_ = success ? (networks_.empty() ? "No networks found" : "Select a network")
                    : "Network scan failed";
  dirty_ = true;
}

void WifiUiController::setConnectionStatus(WifiState state, const std::string& ip) {
  state_ = state;
  ip_address_ = state == WifiState::Connected ? ip : std::string{};
  if (state == WifiState::Connected) status_ = "Connected";
  else if (state == WifiState::Connecting) status_ = "Connecting";
  else if (state == WifiState::Error) status_ = "Connection error";
  else status_ = "Disconnected";
  page_ = WifiUiPage::Status;
  dirty_ = true;
}

bool WifiUiController::consumeDirty() {
  const bool was_dirty = dirty_;
  dirty_ = false;
  return was_dirty;
}

WifiUiSnapshot WifiUiController::snapshot() const {
  static const std::string no_ssid;
  WifiUiSnapshot result;
  result.page = page_;
  result.selected = selected_;
  result.state = state_;
  std::snprintf(result.ip_address.data(), result.ip_address.size(), "%s",
                ip_address_.c_str());
  std::snprintf(result.status.data(), result.status.size(), "%s", status_.c_str());
  result.keyboard_selected = keyboard_.selectedIndex();
  result.keyboard_layout = keyboard_.layout();
  for (std::size_t i = 0; i < keyboard_.keyCount(); ++i)
    result.keyboard_keys[i] = keyboard_.keyAt(i).label;

  const std::string& visible_ssid =
      page_ == WifiUiPage::Password ? pending_ssid_ :
      (page_ == WifiUiPage::Status ? active_ssid_ : no_ssid);
  if (!visible_ssid.empty()) {
    std::snprintf(result.selected_ssid.data(), result.selected_ssid.size(), "%s",
                  visible_ssid.c_str());
  } else if (page_ == WifiUiPage::Networks && selected_ < networks_.size()) {
    std::snprintf(result.selected_ssid.data(), result.selected_ssid.size(), "%s",
                  networks_[selected_].ssid.c_str());
  }

  const std::size_t mask_length =
      std::min(password_.characterCount(), result.password_mask.size() - 1);
  std::fill_n(result.password_mask.data(), mask_length, '*');

  if (page_ == WifiUiPage::Networks && !networks_.empty()) {
    constexpr std::size_t visible = WifiUiSnapshot::kVisibleNetworks;
    result.first_network = selected_ >= visible ? selected_ - visible + 1 : 0;
    const std::size_t end = std::min(networks_.size(), result.first_network + visible);
    for (std::size_t index = result.first_network; index < end; ++index) {
      auto& row = result.networks[result.network_count++];
      const auto& ap = networks_[index];
      std::snprintf(row.data(), row.size(), "%s  %d dBm%s", ap.ssid.c_str(),
                    static_cast<int>(ap.rssi), ap.secured ? "  *" : "");
    }
  }
  return result;
}

WifiUiCommand WifiUiController::takeCommand() {
  auto result = std::move(command_);
  command_ = {};
  return result;
}

void WifiUiController::requestConnect(const std::string& ssid,
                                      const std::string& password) {
  active_ssid_ = ssid;
  command_ = {WifiUiCommandKind::Connect, ssid, password};
  page_ = WifiUiPage::Status;
  status_ = "Connecting";
  dirty_ = true;
}

}  // namespace amir::boot_hub
