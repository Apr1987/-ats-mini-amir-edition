#pragma once

#include "wifi_service.hpp"

namespace amir::boot_hub {

// ESP-IDF station-mode adapter. It owns Wi-Fi initialization and exposes
// scan/connect/status primitives; credentials remain in a separate store.
class EspIdfWifiDriver final : public IWifiDriver {
 public:
  bool initialize();

  bool scan(std::vector<WifiAccessPoint>& networks) override;
  bool beginConnect(const std::string& ssid, const std::string& password) override;
  bool disconnect() override;
  bool connected() const override;
  bool currentSsid(std::string& ssid) const override;
  bool localIp(std::string& address) const override;

 private:
  bool initialized_ = false;
};

}  // namespace amir::boot_hub
