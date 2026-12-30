#include "esp_idf_wifi_driver.hpp"

#include <algorithm>
#include <cstring>
#include <string>
#include <utility>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"

namespace amir::boot_hub {
namespace {

constexpr char kMemoryTag[] = "BOOT_WIFI_MEM";

void logHeapSnapshot(const char* stage) {
  constexpr std::uint32_t internal_caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
  constexpr std::uint32_t psram_caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
  ESP_LOGI(kMemoryTag,
           "%s internal: total=%u free=%u largest=%u min_free=%u", stage,
           static_cast<unsigned>(heap_caps_get_total_size(internal_caps)),
           static_cast<unsigned>(heap_caps_get_free_size(internal_caps)),
           static_cast<unsigned>(heap_caps_get_largest_free_block(internal_caps)),
           static_cast<unsigned>(heap_caps_get_minimum_free_size(internal_caps)));
  ESP_LOGI(kMemoryTag,
           "%s PSRAM: total=%u free=%u largest=%u min_free=%u", stage,
           static_cast<unsigned>(heap_caps_get_total_size(psram_caps)),
           static_cast<unsigned>(heap_caps_get_free_size(psram_caps)),
           static_cast<unsigned>(heap_caps_get_largest_free_block(psram_caps)),
           static_cast<unsigned>(heap_caps_get_minimum_free_size(psram_caps)));
}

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
    // Do not let the Wi-Fi driver persist SSID/password data in NVS.
    config.nvs_enable = false;
    const esp_err_t init_result = esp_wifi_init(&config);
    if (init_result != ESP_OK && init_result != ESP_ERR_INVALID_STATE) return false;
    g_wifi_initialized = true;
  }

  if (scan_handler_ == nullptr) {
    const esp_err_t result = esp_event_handler_instance_register(
        WIFI_EVENT, WIFI_EVENT_SCAN_DONE, &EspIdfWifiDriver::onWifiEvent, this,
        &scan_handler_);
    if (result != ESP_OK) return false;
  }
  if (disconnect_handler_ == nullptr) {
    const esp_err_t result = esp_event_handler_instance_register(
        WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, &EspIdfWifiDriver::onWifiEvent, this,
        &disconnect_handler_);
    if (result != ESP_OK) return false;
  }
  if (got_ip_handler_ == nullptr) {
    const esp_err_t result = esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, &EspIdfWifiDriver::onWifiEvent, this,
        &got_ip_handler_);
    if (result != ESP_OK) return false;
  }
  if (lost_ip_handler_ == nullptr) {
    const esp_err_t result = esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_LOST_IP, &EspIdfWifiDriver::onWifiEvent, this,
        &lost_ip_handler_);
    if (result != ESP_OK) return false;
  }

  if (esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK) return false;

  const esp_err_t start_result = esp_wifi_start();
  if (start_result != ESP_OK && start_result != ESP_ERR_WIFI_CONN &&
      start_result != ESP_ERR_INVALID_STATE) {
    return false;
  }

  initialized_ = true;
  logHeapSnapshot("after-wifi-driver-init");
  return true;
}

void EspIdfWifiDriver::onWifiEvent(void* argument, esp_event_base_t event_base,
                                   int32_t event_id, void* event_data) {
  if (argument == nullptr) return;
  auto* self = static_cast<EspIdfWifiDriver*>(argument);

  if (event_base == WIFI_EVENT) {
    if (event_id == WIFI_EVENT_SCAN_DONE) {
      self->scan_done_.store(true, std::memory_order_release);
    } else if (event_id == WIFI_EVENT_STA_DISCONNECTED) {
      // Association loss invalidates any previously leased address.
      self->has_ip_.store(false, std::memory_order_release);
    }
    return;
  }

  if (event_base == IP_EVENT) {
    if (event_id == IP_EVENT_STA_GOT_IP && event_data != nullptr) {
      const auto* event = static_cast<const ip_event_got_ip_t*>(event_data);
      self->has_ip_.store(event->ip_info.ip.addr != 0, std::memory_order_release);
    } else if (event_id == IP_EVENT_STA_LOST_IP) {
      self->has_ip_.store(false, std::memory_order_release);
    }
  }
}

bool EspIdfWifiDriver::startScan() {
  if (!initialize() || scan_pending_) return false;

  wifi_scan_config_t scan_config{};
  scan_config.show_hidden = true;
  scan_done_.store(false, std::memory_order_release);

  // Blocking=false: the UI/runtime task returns immediately.
  if (esp_wifi_scan_start(&scan_config, false) != ESP_OK) return false;
  scan_pending_ = true;
  return true;
}

WifiScanProgress EspIdfWifiDriver::pollScan(std::vector<WifiAccessPoint>& networks) {
  if (!scan_pending_) return WifiScanProgress::Idle;
  if (!scan_done_.load(std::memory_order_acquire)) return WifiScanProgress::Running;

  networks.clear();
  uint16_t count = 0;
  if (esp_wifi_scan_get_ap_num(&count) != ESP_OK) {
    scan_pending_ = false;
    return WifiScanProgress::Failed;
  }

  // Bound stack and heap use. The UI only needs a useful shortlist, not every
  // beacon in a crowded environment.
  constexpr uint16_t kMaxAccessPoints = 32;
  uint16_t returned = std::min(count, kMaxAccessPoints);
  if (returned > 0 && esp_wifi_scan_get_ap_records(&returned, scan_records_) != ESP_OK) {
    scan_pending_ = false;
    return WifiScanProgress::Failed;
  }

  networks.reserve(returned);
  for (uint16_t i = 0; i < returned; ++i) {
    WifiAccessPoint ap;
    const auto* ssid = reinterpret_cast<const char*>(scan_records_[i].ssid);
    ap.ssid.assign(ssid, strnlen(ssid, sizeof(scan_records_[i].ssid)));
    ap.rssi = scan_records_[i].rssi;
    ap.channel = scan_records_[i].primary;
    ap.secured = scan_records_[i].authmode != WIFI_AUTH_OPEN;
    networks.push_back(std::move(ap));
  }

  scan_pending_ = false;
  logHeapSnapshot("after-wifi-scan-results");
  return WifiScanProgress::Complete;
}

bool EspIdfWifiDriver::beginConnect(const std::string& ssid, const std::string& password) {
  if (!initialize() || ssid.empty() || ssid.size() > 32 || password.size() > 63) {
    return false;
  }

  has_ip_.store(false, std::memory_order_release);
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
  if (result == ESP_OK || result == ESP_ERR_WIFI_NOT_CONNECT) {
    has_ip_.store(false, std::memory_order_release);
    return true;
  }
  return false;
}

bool EspIdfWifiDriver::connected() const {
  // Association alone is not enough: the UI must not report success until
  // DHCP has supplied a usable IPv4 address.
  if (!initialized_ || !has_ip_.load(std::memory_order_acquire) ||
      g_station_netif == nullptr) {
    return false;
  }
  esp_netif_ip_info_t info{};
  return esp_netif_get_ip_info(g_station_netif, &info) == ESP_OK && info.ip.addr != 0;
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
  if (!initialized_ || g_station_netif == nullptr) return false;
  esp_netif_ip_info_t info{};
  if (esp_netif_get_ip_info(g_station_netif, &info) != ESP_OK || info.ip.addr == 0) {
    return false;
  }
  char buffer[16]{};
  const char* converted = esp_ip4addr_ntoa(&info.ip, buffer, sizeof(buffer));
  if (converted == nullptr) return false;
  address.assign(converted);
  return true;
}

}  // namespace amir::boot_hub
