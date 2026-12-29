#include "esp_idf_https_package_source.hpp"

#include "catalog_repository.hpp"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"

#include <algorithm>
#include <cstdint>
#include <string>

namespace amir::boot_hub {
namespace {
constexpr std::size_t kMaximumPackageBytes = 6U * 1024U * 1024U;
constexpr std::size_t kDeliveryChunkBytes = 1024U;
constexpr int kHttpTimeoutMs = 20000;

struct PackageStreamContext {
  IPackageChunkSink* sink = nullptr;
  esp_http_client_handle_t client = nullptr;
  std::size_t received = 0;
  bool too_large = false;
  bool sink_failed = false;
  OperationResult sink_result{OperationCode::Ok, "Package stream accepted."};
};

esp_err_t onPackageHttpEvent(esp_http_client_event_t* event) {
  if (event == nullptr || event->user_data == nullptr) return ESP_OK;
  if (event->event_id != HTTP_EVENT_ON_DATA || event->data == nullptr ||
      event->data_len <= 0) return ESP_OK;

  auto* context = static_cast<PackageStreamContext*>(event->user_data);
  // Never send an error/redirect body into the flash staging sink.
  if (esp_http_client_get_status_code(context->client) != 200) {
    context->sink_failed = true;
    context->sink_result = {OperationCode::NetworkUnavailable,
                            "Package server did not return HTTP 200."};
    return ESP_FAIL;
  }
  const auto incoming = static_cast<std::size_t>(event->data_len);
  if (incoming > kMaximumPackageBytes -
                     std::min(kMaximumPackageBytes, context->received)) {
    context->too_large = true;
    return ESP_FAIL;
  }

  const auto* bytes = static_cast<const std::uint8_t*>(event->data);
  std::size_t offset = 0;
  while (offset < incoming) {
    const auto count = std::min(kDeliveryChunkBytes, incoming - offset);
    context->sink_result = context->sink->consume(bytes + offset, count);
    if (!context->sink_result.ok()) {
      context->sink_failed = true;
      return ESP_FAIL;
    }
    context->received += count;
    offset += count;
  }
  return ESP_OK;
}
}  // namespace

OperationResult EspIdfHttpsPackageSource::fetch(
    std::string_view, std::vector<std::uint8_t>& output) {
  output.clear();
  return {OperationCode::Unsupported,
          "HTTPS package source only supports bounded streaming."};
}

OperationResult EspIdfHttpsPackageSource::fetchChunks(
    std::string_view uri, IPackageChunkSink& sink) {
  if (!CatalogRepository::validHttpsUrl(uri) || uri.size() > 1024U) {
    return {OperationCode::InvalidPackage,
            "Package URL must be a valid HTTPS address."};
  }

  const std::string url(uri);
  PackageStreamContext context{};
  context.sink = &sink;

  esp_http_client_config_t config{};
  config.url = url.c_str();
  config.timeout_ms = kHttpTimeoutMs;
  config.buffer_size = static_cast<int>(kDeliveryChunkBytes);
  config.event_handler = onPackageHttpEvent;
  config.user_data = &context;
  config.crt_bundle_attach = esp_crt_bundle_attach;
  config.keep_alive_enable = false;
  config.disable_auto_redirect = true;

  esp_http_client_handle_t client = esp_http_client_init(&config);
  if (client == nullptr) {
    return {OperationCode::NetworkUnavailable,
            "Unable to initialize the package HTTPS client."};
  }

  context.client = client;
  const esp_err_t performed = esp_http_client_perform(client);
  const int status = esp_http_client_get_status_code(client);
  const bool complete = esp_http_client_is_complete_data_received(client);
  esp_http_client_cleanup(client);

  if (context.sink_failed) return context.sink_result;
  if (context.too_large) {
    return {OperationCode::InvalidPackage,
            "Package response exceeded the 6 MiB safety limit."};
  }
  if (performed != ESP_OK || status != 200 || !complete ||
      context.received == 0U) {
    return {OperationCode::NetworkUnavailable,
            "Package HTTPS transfer failed, redirected, or was incomplete."};
  }
  return {OperationCode::Ok, "Package downloaded through bounded HTTPS streaming."};
}

}  // namespace amir::boot_hub
