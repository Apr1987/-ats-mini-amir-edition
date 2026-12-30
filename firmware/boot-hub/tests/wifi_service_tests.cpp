#include "wifi_service.hpp"

#include <cassert>
#include <map>
#include <string>
#include <vector>

using namespace amir::boot_hub;

class FakeWifiDriver final : public IWifiDriver {
 public:
  bool startScan() override {
    if (scanFails || scanActive) return false;
    scanActive = true;
    return true;
  }
  WifiScanProgress pollScan(std::vector<WifiAccessPoint>& out) override {
    if (!scanActive) return WifiScanProgress::Idle;
    if (scanPending) return WifiScanProgress::Running;
    if (scanFails) {
      scanActive = false;
      return WifiScanProgress::Failed;
    }
    out = {{"Home", -42, 6, true}, {"Guest", -71, 11, false}};
    scanActive = false;
    return WifiScanProgress::Complete;
  }
  bool beginConnect(const std::string& ssid, const std::string& password) override {
    lastSsid = ssid;
    lastPassword = password;
    if (connectFails) return false;
    isAssociated = connectImmediately;
    hasIp = connectImmediately;
    return true;
  }
  bool disconnect() override {
    isAssociated = false;
    hasIp = false;
    ++disconnectCount;
    return true;
  }
  bool connected() const override { return hasIp; }
  bool currentSsid(std::string& out) const override {
    if (!connected()) return false;
    out = lastSsid;
    return true;
  }
  bool localIp(std::string& out) const override {
    if (!connected()) return false;
    out = "192.168.1.24";
    return true;
  }
  bool scanFails = false;
  bool scanPending = false;
  bool scanActive = false;
  bool connectFails = false;
  bool connectImmediately = false;
  bool isAssociated = false;
  bool hasIp = false;
  unsigned disconnectCount = 0;
  std::string lastSsid;
  std::string lastPassword;
};

class FakeCredentials final : public IWifiCredentialStore {
 public:
  bool save(const std::string& ssid, const std::string& password) override {
    ++saveCount;
    values[ssid] = password;
    return !saveFails;
  }
  bool load(const std::string& ssid, std::string& password) const override {
    auto it = values.find(ssid);
    if (it == values.end()) return false;
    password = it->second;
    return true;
  }
  bool erase(const std::string& ssid) override { return values.erase(ssid) == 1; }
  bool saveFails = false;
  unsigned saveCount = 0;
  std::map<std::string, std::string> values;
};

int main() {
  FakeWifiDriver driver;
  FakeCredentials credentials;
  WifiService wifi(driver, credentials);

  std::vector<WifiAccessPoint> networks;
  assert(wifi.startScan());
  driver.scanPending = true;
  assert(wifi.pollScan(networks) == WifiScanProgress::Running);
  assert(networks.empty());
  driver.scanPending = false;
  assert(wifi.pollScan(networks) == WifiScanProgress::Complete);
  assert(networks.size() == 2);
  assert(networks[0].ssid == "Home");
  assert(networks[0].secured);
  assert(wifi.pollScan(networks) == WifiScanProgress::Idle);

  assert(!wifi.connect("", "12345678"));
  assert(wifi.lastError() == WifiError::InvalidSsid);
  assert(!wifi.connect("Home", "short"));
  assert(wifi.lastError() == WifiError::InvalidPassword);

  // Temporary UI connections must never touch persistent credential storage.
  const unsigned saves_before_temporary = credentials.saveCount;
  assert(wifi.connectTemporary("Guest", "sessionpass"));
  assert(credentials.saveCount == saves_before_temporary);
  assert(credentials.values.count("Guest") == 0);
  assert(driver.lastPassword == "sessionpass");

  // Wi-Fi association without a DHCP lease must remain in Connecting.
  driver.isAssociated = true;
  assert(!driver.connected());
  wifi.tick(5000);
  assert(wifi.state() == WifiState::Connecting);
  std::string ip;
  assert(!wifi.ipAddress(ip));

  // The service reports Connected only after the driver exposes a valid IP.
  driver.hasIp = true;
  wifi.tick(1);
  assert(wifi.state() == WifiState::Connected);
  assert(wifi.ipAddress(ip));
  assert(ip == "192.168.1.24");
  wifi.disconnect();

  // A connection that never obtains an IP expires at the existing deadline.
  assert(wifi.connectTemporary("Unreachable", "sessionpass"));
  assert(wifi.state() == WifiState::Connecting);
  wifi.tick(WifiService::kConnectionTimeoutMs - 1);
  assert(wifi.state() == WifiState::Connecting);
  wifi.tick(1);
  assert(wifi.state() == WifiState::Error);
  assert(wifi.lastError() == WifiError::ConnectFailed);
  assert(driver.disconnectCount >= 2);

  assert(wifi.connect("Home", "password123"));
  assert(wifi.state() == WifiState::Connecting);
  assert(credentials.values["Home"] == "password123");
  assert(credentials.saveCount == 1);
  driver.isAssociated = true;
  assert(!driver.connected());
  driver.hasIp = true;
  assert(wifi.refresh() == WifiState::Connected);

  assert(wifi.ipAddress(ip));
  assert(ip == "192.168.1.24");

  assert(wifi.disconnect());
  assert(wifi.state() == WifiState::Disconnected);
  assert(wifi.reconnectSaved("Home"));
  assert(driver.lastPassword == "password123");
  assert(credentials.saveCount == 1);  // Reconnect must not rewrite persistent credentials.

  driver.isAssociated = true;
  driver.hasIp = true;
  assert(wifi.forget("Home"));
  assert(!driver.isAssociated && !driver.hasIp);
  assert(wifi.state() == WifiState::Disconnected);
  assert(credentials.values.count("Home") == 0);
  assert(!wifi.reconnectSaved("Home"));

  assert(wifi.startScan());
  driver.scanFails = true;
  assert(wifi.pollScan(networks) == WifiScanProgress::Failed);
  assert(wifi.lastError() == WifiError::ScanFailed);
  return 0;
}
