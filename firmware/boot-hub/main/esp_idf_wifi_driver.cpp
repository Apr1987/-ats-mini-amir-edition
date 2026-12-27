#include "esp_idf_wifi_driver.hpp"

#include <algorithm>
#include <cstring>
#include <string>

#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "lwip/ip4_addr.h"

namespace amir::boot_hub {
namespace {

esp_netif_t* g_station_netif = nullptr;
bool g_wifi_initialized = false;

bool acceptableInitResult(esp_err_t result) {
  return result == ESP_OK || result == ESP_ERR_INVALID_STATE;
}

}  // namespace

bool EspIdfWifiDriver::initialize() {
  if (initialized_) return true;

  if (!acceptableInitResult(esp_netif_init())) return false;
  if (!acceptableInitResult(esp_event_loop_create_default())) return false;

  if (g_station_netif == nullptr) {
    g_station_netif = esp_netif_create_default_wifi_sta();
    if (g_station_netif == nullptr) return false;
  }

  if (!g_wifi_initialized) {
    wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    const esp_err_t init_result = esp_wifi_init(&config);
    if (init_result != ESP_OK && init_result != ESP_ERR_INVALID_STATE) return false;
    g_wifi_initialized = true;
  }

  // Keep the Wi-Fi driver itself RAM-only. Saved credentials belong to the\n  // BOOT HUB credential store, never to the ESP-IDF Wi-Fi NVS namespace.\n  if (esp_wifi_set_storage(WIFI_STORAGE_RAM) != ESP_OK) return false;\n\n  if (esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK) return false;

  const esp_err_t start_result = esp_wifi_start();
  if (start_result != ESP_OK && start_result != ESP_ERR_WIFI_CONN &&
      start_result != ESP_ERR_INVALID_STATE) {
    return false;
  }

  initialized_ = true;
  return true;
}

bool EspIdfWifiDriver::scan(std::vector<WifiAccessPoint>& networks) {
  networks.clear();
  if (!initialize()) return false;

  wifi_scan_config_t scan_config{};
  scan_config.show_hidden = true;
  if (esp_wifi_scan_start(&scan_config, true) != ESP_OK) return false;

  uint16_t count = 0;
  if (esp_wifi_scan_get_ap_num(&count) != ESP_OK) return false;
  if (count == 0) return true;

  std::vector<wifi_ap_record_t> records(count);
  if (esp_wifi_scan_get_ap_records(&count, records.data()) != ESP_OK) return false;
  records.resize(count);

  networks.reserve(records.size());
  for (const auto& record : records) {
    WifiAccessPoint ap;
    const auto* ssid = reinterpret_cast<const char*>(record.ssid);
    const std::size_t length = strnlen(ssid, sizeof(record.ssid));
    ap.ssid.assign(ssid, length);
    ap.rssi = record.rssi;
    ap.channel = record.primary;
    ap.secured = record.authmode != WIFI_AUTH_OPEN;
    networks.push_back(std::move(ap));
  }
  return true;
}

bool EspIdfWifiDriver::beginConnect(const std::string& ssid, const std::string& password) {
  if (!initialize() || ssid.empty() || ssid.size() > 32 || password.size() > 63) {
    return false;
  }

  wifi_config_t config{};
  std::memcpy(config.sta.ssid, ssid.data(), ssid.size());
  std::memcpy(config.sta.password, password.data(), password.size());
  config.sta.threshold.authmode = password.empty() ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;

  if (esp_wifi_set_config(WIFI_IF_STA, &config) != ESP_OK) return false;
  const esp_err_t result = esp_wifi_connect();
  return result == ESP_OK || result == ESP_ERR_WIFI_CONN;
}

bool EspIdfWifiDriver::disconnect() {
  if (!initialize()) return false;
  const esp_err_t result = esp_wifi_disconnect();
  return result == ESP_OK || result == ESP_ERR_WIFI_NOT_CONNECT;
}

bool EspIdfWifiDriver::connected() const {
  if (!initialized_) return false;
  wifi_ap_record_t record{};
  return esp_wifi_sta_get_ap_info(&record) == ESP_OK;
}

bool EspIdfWifiDriver::currentSsid(std::string& ssid) const {
  ssid.clear();
  if (!connected()) return false;
  wifi_ap_record_t record{};
  if (esp_wifi_sta_get_ap_info(&record) != ESP_OK) return false;
  const auto* value = reinterpret_cast<const char*>(record.ssid);
  ssid.assign(value, strnlen(value, sizeof(record.ssid)));
  return !ssid.empty();
}

bool EspIdfWifiDriver::localIp(std::string& address) const {
  address.clear();
  if (!initialized_ || g_station_netif == nullptr || !connected()) return false;
  esp_netif_ip_info_t info{};
  if (esp_netif_get_ip_info(g_station_netif, &info) != ESP_OK || info.ip.addr == 0) {
    return false;
  }
  char buffer[16]{};
  const char* converted = ip4addr_ntoa(&info.ip, buffer);
  if (converted == nullptr) return false;
  address.assign(converted);
  return true;
}

}  // namespace amir::boot_hub
