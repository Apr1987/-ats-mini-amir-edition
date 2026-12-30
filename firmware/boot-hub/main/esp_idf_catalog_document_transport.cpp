#include "esp_idf_catalog_document_transport.hpp"

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <algorithm>
#include <utility>

namespace amir::boot_hub {
namespace {
constexpr char kTag[] = "BOOT_HUB_CATALOG";
constexpr uint32_t kTimeoutMs = 12000;
// FreeRTOS xTaskCreate stack depth is expressed in StackType_t words.
constexpr uint32_t kTaskStackWords = 3072;
constexpr UBaseType_t kTaskPriority = 4;

struct HttpBody {
  std::vector<std::uint8_t>* bytes = nullptr;
  std::size_t maximum = 0;
  bool overflow = false;
};

esp_err_t onHttpEvent(esp_http_client_event_t* event) {
  if (event == nullptr || event->user_data == nullptr) return ESP_OK;
  auto* body = static_cast<HttpBody*>(event->user_data);
  if (event->event_id != HTTP_EVENT_ON_DATA || event->data == nullptr ||
      event->data_len <= 0) return ESP_OK;

  const auto incoming = static_cast<std::size_t>(event->data_len);
  if (incoming > body->maximum -
          std::min(body->maximum, body->bytes->size())) {
    body->overflow = true;
    return ESP_FAIL;
  }
  const auto* begin = static_cast<const std::uint8_t*>(event->data);
  body->bytes->insert(body->bytes->end(), begin, begin + incoming);
  return ESP_OK;
}

OperationResult fetchHttps(const std::string& url, std::size_t maximum,
                           std::vector<std::uint8_t>& output) {
  output.clear();
  HttpBody body{&output, maximum, false};
  esp_http_client_config_t config{};
  config.url = url.c_str();
  config.timeout_ms = static_cast<int>(kTimeoutMs);
  config.event_handler = onHttpEvent;
  config.user_data = &body;
  config.crt_bundle_attach = esp_crt_bundle_attach;
  config.keep_alive_enable = false;
  config.disable_auto_redirect = true;

  esp_http_client_handle_t client = esp_http_client_init(&config);
  if (client == nullptr)
    return {OperationCode::NetworkUnavailable,
            "Unable to initialize the HTTPS client."};

  const esp_err_t performed = esp_http_client_perform(client);
  const int status = esp_http_client_get_status_code(client);
  const bool received = esp_http_client_is_complete_data_received(client);
  esp_http_client_cleanup(client);

  if (body.overflow) {
    output.clear();
    return {OperationCode::InvalidPackage,
            "HTTPS response exceeded its configured size limit."};
  }
  if (performed != ESP_OK || !received || status != 200 || output.empty()) {
    output.clear();
    ESP_LOGW(kTag, "HTTPS fetch failed: err=%s status=%d complete=%d",
             esp_err_to_name(performed), status, received ? 1 : 0);
    return {OperationCode::NetworkUnavailable,
            "HTTPS request failed, redirected, or returned an incomplete response."};
  }
  return {OperationCode::Ok, "HTTPS response received."};
}
}  // namespace

EspIdfCatalogDocumentTransport::~EspIdfCatalogDocumentTransport() {
  cancel();
  // The worker owns this object until it exits. Destruction is delayed until
  // the bounded HTTP timeout has released all callbacks.
  while (active_.load(std::memory_order_acquire)) vTaskDelay(1);
}

OperationResult EspIdfCatalogDocumentTransport::start(
    std::string_view https_url, std::size_t maximum_document_bytes,
    std::size_t maximum_signature_bytes) {
  if (active_.load(std::memory_order_acquire))
    return {OperationCode::Busy, "A catalog HTTPS transfer is pending."};
  // A cancelled coordinator does not poll the abandoned result. Once the
  // worker has exited, discard that completed payload here so cancellation
  // cannot permanently block every subsequent catalog refresh.
  if (completed_.exchange(false, std::memory_order_acq_rel)) {
    document_.clear();
    signature_.clear();
    url_.clear();
  }
  if (https_url.empty() || https_url.size() > 512U ||
      maximum_document_bytes == 0U || maximum_signature_bytes == 0U)
    return {OperationCode::InvalidPackage, "Invalid HTTPS transfer bounds."};

  url_.assign(https_url);
  maximum_document_bytes_ = maximum_document_bytes;
  maximum_signature_bytes_ = maximum_signature_bytes;
  document_.clear();
  signature_.clear();
  result_ = {OperationCode::Busy, "HTTPS transfer is running."};
  cancelled_.store(false, std::memory_order_release);
  completed_.store(false, std::memory_order_release);
  active_.store(true, std::memory_order_release);

  const BaseType_t created = xTaskCreate(
      &EspIdfCatalogDocumentTransport::taskEntry, "catalog_https",
      kTaskStackWords, this, kTaskPriority, nullptr);
  if (created != pdPASS) {
    active_.store(false, std::memory_order_release);
    result_ = {OperationCode::NetworkUnavailable,
               "Unable to create the catalog HTTPS worker."};
    completed_.store(false, std::memory_order_release);
    return result_;
  }
  return {OperationCode::Ok, "Catalog HTTPS transfer started."};
}

OperationResult EspIdfCatalogDocumentTransport::poll(
    std::vector<std::uint8_t>& document,
    std::vector<std::uint8_t>& signature, bool& complete) {
  complete = false;
  if (active_.load(std::memory_order_acquire))
    return {OperationCode::Busy, "Catalog HTTPS transfer is in progress."};
  if (!completed_.exchange(false, std::memory_order_acq_rel))
    return {OperationCode::Unsupported, "No completed HTTPS transfer is ready."};

  complete = true;
  if (result_.ok()) {
    document = std::move(document_);
    signature = std::move(signature_);
  } else {
    document.clear();
    signature.clear();
    document_.clear();
    signature_.clear();
  }
  const OperationResult result = result_;
  url_.clear();
  return result;
}

void EspIdfCatalogDocumentTransport::cancel() noexcept {
  if (active_.load(std::memory_order_acquire))
    cancelled_.store(true, std::memory_order_release);
}

void EspIdfCatalogDocumentTransport::taskEntry(void* context) {
  auto* self = static_cast<EspIdfCatalogDocumentTransport*>(context);
  self->run();
  vTaskDelete(nullptr);
}

void EspIdfCatalogDocumentTransport::run() noexcept {
  result_ = fetchHttps(url_, maximum_document_bytes_, document_);
  if (result_.ok() && !cancelled_.load(std::memory_order_acquire)) {
    std::string signature_url = url_;
    const auto query_or_fragment = signature_url.find_first_of("?#");
    if (query_or_fragment == std::string::npos)
      signature_url += ".sig";
    else
      signature_url.insert(query_or_fragment, ".sig");
    result_ = fetchHttps(signature_url, maximum_signature_bytes_, signature_);
  }

  if (cancelled_.load(std::memory_order_acquire)) {
    document_.clear();
    signature_.clear();
    result_ = {OperationCode::NetworkUnavailable,
               "Catalog HTTPS transfer was cancelled."};
  }
  completed_.store(true, std::memory_order_release);
  active_.store(false, std::memory_order_release);
}

}  // namespace amir::boot_hub
