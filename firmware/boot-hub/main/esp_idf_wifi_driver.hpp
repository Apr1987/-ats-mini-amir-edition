#pragma once

#include <atomic>

#include "esp_event.h"
#include "wifi_service.hpp"

namespace amir::boot_hub {

// ESP-IDF station-mode adapter. Scans are event-driven and never wait for
// the radio scan to finish on the caller's UI task. A connection is considered
// ready only after DHCP supplies a non-zero IPv4 address.
class EspIdfWifiDriver final : public IWifiDriver {
 public:
  bool initialize();

  bool startScan() override;
  WifiScanProgress pollScan(std::vector<WifiAccessPoint>& networks) override;
  bool beginConnect(const std::string& ssid, const std::string& password) override;
  bool disconnect() override;
  bool connected() const override;
  bool currentSsid(std::string& ssid) const override;
  bool localIp(std::string& address) const override;

 private:
  static void onWifiEvent(void* argument, esp_event_base_t event_base,
                          int32_t event_id, void* event_data);

  bool initialized_ = false;
  bool scan_pending_ = false;
  std::atomic<bool> scan_done_{false};
  std::atomic<bool> has_ip_{false};
  esp_event_handler_instance_t scan_handler_ = nullptr;
  esp_event_handler_instance_t disconnect_handler_ = nullptr;
  esp_event_handler_instance_t got_ip_handler_ = nullptr;
  esp_event_handler_instance_t lost_ip_handler_ = nullptr;
};

}  // namespace amir::boot_hub
