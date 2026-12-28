#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace amir::boot_hub {

enum class WifiState : uint8_t { Disabled, Disconnected, Connecting, Connected, Error };
enum class WifiError : uint8_t {
  None, InvalidSsid, InvalidPassword, ScanFailed, ConnectFailed, StorageFailed
};

enum class WifiScanProgress : uint8_t { Idle, Running, Complete, Failed };

struct WifiAccessPoint {
  std::string ssid;
  int16_t rssi = 0;
  uint8_t channel = 0;
  bool secured = false;
};

class IWifiDriver {
 public:
  virtual ~IWifiDriver() = default;
  virtual bool startScan() = 0;
  virtual WifiScanProgress pollScan(std::vector<WifiAccessPoint>& networks) = 0;
  virtual bool beginConnect(const std::string& ssid, const std::string& password) = 0;
  virtual bool disconnect() = 0;
  virtual bool connected() const = 0;
  virtual bool currentSsid(std::string& ssid) const = 0;
  virtual bool localIp(std::string& address) const = 0;
};

class IWifiCredentialStore {
 public:
  virtual ~IWifiCredentialStore() = default;
  virtual bool save(const std::string& ssid, const std::string& password) = 0;
  virtual bool load(const std::string& ssid, std::string& password) const = 0;
  virtual bool erase(const std::string& ssid) = 0;
};

class WifiService {
 public:
  static constexpr uint32_t kConnectionTimeoutMs = 30000;

  WifiService(IWifiDriver& driver, IWifiCredentialStore& credentials);

  bool startScan();
  WifiScanProgress pollScan(std::vector<WifiAccessPoint>& networks);
  // Persistent connection. Credentials are stored only after driver setup succeeds.
  bool connect(const std::string& ssid, const std::string& password);
  // Session-only connection. The credential store is never accessed.
  bool connectTemporary(const std::string& ssid, const std::string& password);
  bool reconnectSaved(const std::string& ssid);
  bool disconnect();
  bool forget(const std::string& ssid);
  WifiState refresh();
  void tick(uint32_t elapsed_ms);

  WifiState state() const { return state_; }
  WifiError lastError() const { return last_error_; }
  bool ipAddress(std::string& address) const;

 private:
  static bool validCredentials(const std::string& ssid, const std::string& password);
  bool startConnection(const std::string& ssid, const std::string& password,
                       bool persist_credentials);

  IWifiDriver& driver_;
  IWifiCredentialStore& credentials_;
  WifiState state_ = WifiState::Disconnected;
  WifiError last_error_ = WifiError::None;
  bool scan_active_ = false;
  uint32_t connection_elapsed_ms_ = 0;
};

}  // namespace amir::boot_hub
