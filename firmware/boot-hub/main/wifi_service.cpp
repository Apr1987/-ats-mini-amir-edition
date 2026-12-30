#include "wifi_service.hpp"

namespace amir::boot_hub {

WifiService::WifiService(IWifiDriver& driver, IWifiCredentialStore& credentials)
    : driver_(driver), credentials_(credentials) {}

bool WifiService::validCredentials(const std::string& ssid, const std::string& password) {
  if (ssid.empty() || ssid.size() > 32) return false;
  return password.empty() || (password.size() >= 8 && password.size() <= 63);
}

bool WifiService::startScan() {
  last_error_ = WifiError::None;
  if (scan_active_ || !driver_.startScan()) {
    last_error_ = WifiError::ScanFailed;
    return false;
  }
  scan_active_ = true;
  return true;
}

WifiScanProgress WifiService::pollScan(std::vector<WifiAccessPoint>& networks) {
  if (!scan_active_) return WifiScanProgress::Idle;

  const WifiScanProgress progress = driver_.pollScan(networks);
  if (progress == WifiScanProgress::Complete) {
    scan_active_ = false;
    state_ = driver_.connected() ? WifiState::Connected : WifiState::Disconnected;
  } else if (progress == WifiScanProgress::Failed) {
    scan_active_ = false;
    last_error_ = WifiError::ScanFailed;
    state_ = WifiState::Error;
  }
  return progress;
}

bool WifiService::startConnection(const std::string& ssid, const std::string& password,
                                  bool persist_credentials) {
  if (!driver_.beginConnect(ssid, password)) {
    last_error_ = WifiError::ConnectFailed;
    state_ = WifiState::Error;
    connection_elapsed_ms_ = 0;
    return false;
  }
  if (persist_credentials && !credentials_.save(ssid, password)) {
    driver_.disconnect();
    last_error_ = WifiError::StorageFailed;
    state_ = WifiState::Error;
    connection_elapsed_ms_ = 0;
    return false;
  }
  connection_elapsed_ms_ = 0;
  state_ = driver_.connected() ? WifiState::Connected : WifiState::Connecting;
  return true;
}

bool WifiService::connect(const std::string& ssid, const std::string& password) {
  last_error_ = WifiError::None;
  if (ssid.empty() || ssid.size() > 32) {
    last_error_ = WifiError::InvalidSsid;
    return false;
  }
  if (!validCredentials(ssid, password)) {
    last_error_ = WifiError::InvalidPassword;
    return false;
  }
  return startConnection(ssid, password, true);
}

bool WifiService::connectTemporary(const std::string& ssid, const std::string& password) {
  last_error_ = WifiError::None;
  if (ssid.empty() || ssid.size() > 32) {
    last_error_ = WifiError::InvalidSsid;
    return false;
  }
  if (!validCredentials(ssid, password)) {
    last_error_ = WifiError::InvalidPassword;
    return false;
  }
  return startConnection(ssid, password, false);
}

bool WifiService::reconnectSaved(const std::string& ssid) {
  last_error_ = WifiError::None;
  std::string password;
  if (!credentials_.load(ssid, password)) {
    last_error_ = WifiError::StorageFailed;
    return false;
  }
  if (ssid.empty() || ssid.size() > 32) {
    last_error_ = WifiError::InvalidSsid;
    return false;
  }
  if (!validCredentials(ssid, password)) {
    last_error_ = WifiError::InvalidPassword;
    return false;
  }
  // Credentials are already persisted. Reconnect without another NVS write.
  return startConnection(ssid, password, false);
}

bool WifiService::disconnect() {
  last_error_ = WifiError::None;
  if (!driver_.disconnect()) {
    last_error_ = WifiError::ConnectFailed;
    state_ = WifiState::Error;
    return false;
  }
  connection_elapsed_ms_ = 0;
  state_ = WifiState::Disconnected;
  return true;
}

bool WifiService::forget(const std::string& ssid) {
  last_error_ = WifiError::None;
  if (ssid.empty() || !credentials_.erase(ssid)) {
    last_error_ = WifiError::StorageFailed;
    return false;
  }
  std::string active_ssid;
  if (driver_.connected() && driver_.currentSsid(active_ssid) && active_ssid == ssid) {
    if (!driver_.disconnect()) {
      last_error_ = WifiError::ConnectFailed;
      state_ = WifiState::Error;
      return false;
    }
    connection_elapsed_ms_ = 0;
    state_ = WifiState::Disconnected;
  }
  return true;
}

WifiState WifiService::refresh() {
  if (state_ == WifiState::Disabled || state_ == WifiState::Error) return state_;
  if (driver_.connected()) {
    connection_elapsed_ms_ = 0;
    state_ = WifiState::Connected;
  } else if (state_ != WifiState::Connecting) {
    state_ = WifiState::Disconnected;
  }
  return state_;
}

void WifiService::tick(uint32_t elapsed_ms) {
  if (state_ != WifiState::Connecting) return;
  if (driver_.connected()) {
    connection_elapsed_ms_ = 0;
    state_ = WifiState::Connected;
    last_error_ = WifiError::None;
    return;
  }
  const uint32_t remaining = kConnectionTimeoutMs - connection_elapsed_ms_;
  if (elapsed_ms < remaining) {
    connection_elapsed_ms_ += elapsed_ms;
    return;
  }
  connection_elapsed_ms_ = kConnectionTimeoutMs;
  driver_.disconnect();
  state_ = WifiState::Error;
  last_error_ = WifiError::ConnectFailed;
}

bool WifiService::ipAddress(std::string& address) const {
  address.clear();
  return state_ == WifiState::Connected && driver_.localIp(address);
}

}  // namespace amir::boot_hub
