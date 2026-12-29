#include "usb_backup_service.hpp"

#include "driver/usb_serial_jtag.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mbedtls/sha256.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>

namespace amir::boot_hub {
namespace {
constexpr char kTag[] = "AMIR_USB_BACKUP";
constexpr std::uint8_t kGetBackup = 1U;
constexpr std::uint8_t kBackupInfo = 2U;
constexpr std::uint8_t kBackupData = 3U;
constexpr std::uint8_t kBackupEnd = 4U;
constexpr std::uint8_t kRestoreBegin = 5U;
constexpr std::uint8_t kRestoreData = 6U;
constexpr std::uint8_t kRestoreCommit = 7U;
constexpr std::uint8_t kAck = 8U;
constexpr std::uint8_t kError = 9U;
constexpr std::size_t kHeaderBytes = 14U;
constexpr std::size_t kCrcBytes = 4U;
constexpr std::size_t kMaxPayload = 1024U;
constexpr std::uint32_t kTaskStackBytes = 8192U;
constexpr std::uint32_t kMaxImageBytes = 6U * 1024U * 1024U;
constexpr std::uint32_t kMaxBackupBytes = kMaxImageBytes + 4096U + 12U;

std::uint32_t readBe32(const std::uint8_t* p) {
  return (static_cast<std::uint32_t>(p[0]) << 24U) |
         (static_cast<std::uint32_t>(p[1]) << 16U) |
         (static_cast<std::uint32_t>(p[2]) << 8U) |
         static_cast<std::uint32_t>(p[3]);
}
void writeBe32(std::uint8_t* p, std::uint32_t value) {
  p[0] = static_cast<std::uint8_t>(value >> 24U);
  p[1] = static_cast<std::uint8_t>(value >> 16U);
  p[2] = static_cast<std::uint8_t>(value >> 8U);
  p[3] = static_cast<std::uint8_t>(value);
}
std::uint32_t crc32(const std::uint8_t* data, std::size_t size) {
  std::uint32_t crc = 0xFFFFFFFFU;
  for (std::size_t i = 0; i < size; ++i) {
    crc ^= data[i];
    for (unsigned bit = 0; bit < 8U; ++bit)
      crc = (crc >> 1U) ^ (0xEDB88320U & (0U - (crc & 1U)));
  }
  return ~crc;
}
bool validId(std::string_view id) {
  if (id.size() < 2U || id.size() > 31U || id.back() == '-') return false;
  for (std::size_t i = 0; i < id.size(); ++i) {
    const char c = id[i];
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
          (c == '-' && i != 0U))) return false;
  }
  return true;
}
bool validVersion(std::string_view version) {
  if (version.empty() || version.size() > 24U) return false;
  for (char c : version) {
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_' ||
          c == '+')) return false;
  }
  return true;
}
bool validDigest(std::string_view digest) {
  if (digest.size() != 64U) return false;
  for (char c : digest) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
          (c >= 'A' && c <= 'F'))) return false;
  }
  return true;
}
bool digestMatches(const std::uint8_t digest[32], std::string_view expected) {
  static constexpr char hex[] = "0123456789abcdef";
  if (!validDigest(expected)) return false;
  for (std::size_t i = 0; i < 32U; ++i) {
    if (hex[digest[i] >> 4U] !=
            static_cast<char>(expected[i * 2U] >= 'A' && expected[i * 2U] <= 'F'
                                  ? expected[i * 2U] - 'A' + 'a'
                                  : expected[i * 2U]) ||
        hex[digest[i] & 0x0FU] !=
            static_cast<char>(expected[i * 2U + 1U] >= 'A' &&
                                      expected[i * 2U + 1U] <= 'F'
                                  ? expected[i * 2U + 1U] - 'A' + 'a'
                                  : expected[i * 2U + 1U])) return false;
  }
  return true;
}
}  // namespace

bool UsbBackupService::start() noexcept {
  if (started_) return true;
#if defined(CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG_ENABLED) && CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG_ENABLED
  ESP_LOGW(kTag, "USB Serial/JTAG is the active console; binary backup endpoint is disabled to prevent log/data interleaving.");
  return false;
#endif
  if (!usb_serial_jtag_driver_is_driver_installed()) {
    usb_serial_jtag_driver_config_t config{2048U, 2048U};
    if (usb_serial_jtag_driver_install(&config) != ESP_OK) {
      ESP_LOGW(kTag, "USB Serial/JTAG driver install failed; backup transport disabled.");
      return false;
    }
  }
  const BaseType_t created = xTaskCreate(
      &UsbBackupService::taskEntry, "amir_usb_backup", kTaskStackBytes, this, 4U, nullptr);
  if (created != pdPASS) {
    ESP_LOGE(kTag, "USB backup task creation failed.");
    return false;
  }
  started_ = true;
  ESP_LOGI(kTag, "USB Serial/JTAG backup endpoint ready; restore remains fail-closed.");
  return true;
}

void UsbBackupService::taskEntry(void* context) {
  static_cast<UsbBackupService*>(context)->run();
  vTaskDelete(nullptr);
}

bool UsbBackupService::readExact(std::uint8_t* output, std::size_t size) noexcept {
  std::size_t received = 0U;
  while (received < size) {
    const int count = usb_serial_jtag_read_bytes(
        output + received, static_cast<std::uint32_t>(size - received),
        pdMS_TO_TICKS(1000));
    if (count <= 0) return false;
    received += static_cast<std::size_t>(count);
  }
  return true;
}

bool UsbBackupService::sendFrame(std::uint8_t kind, std::uint32_t sequence,
                                 const std::uint8_t* payload,
                                 std::size_t size) noexcept {
  if (size > kMaxPayload || (size != 0U && payload == nullptr)) return false;
  std::array<std::uint8_t, kHeaderBytes + kMaxPayload + kCrcBytes> frame{};
  std::memcpy(frame.data(), "ABHU", 4U);
  frame[4] = 1U;
  frame[5] = kind;
  writeBe32(frame.data() + 6U, sequence);
  writeBe32(frame.data() + 10U, static_cast<std::uint32_t>(size));
  if (size != 0U) std::memcpy(frame.data() + kHeaderBytes, payload, size);
  const std::size_t body_size = kHeaderBytes + size;
  writeBe32(frame.data() + body_size, crc32(frame.data(), body_size));
  const std::size_t frame_size = body_size + kCrcBytes;
  std::size_t sent = 0U;
  while (sent < frame_size) {
    const int count = usb_serial_jtag_write_bytes(
        frame.data() + sent, frame_size - sent, pdMS_TO_TICKS(1000));
    if (count <= 0) return false;
    sent += static_cast<std::size_t>(count);
  }
  return true;
}

void UsbBackupService::handleFrame(const std::uint8_t* frame,
                                   std::size_t size) noexcept {
  if (size < kHeaderBytes + kCrcBytes ||
      std::memcmp(frame, "ABHU", 4U) != 0 || frame[4] != 1U) return;
  const std::uint8_t kind = frame[5];
  const std::uint32_t sequence = readBe32(frame + 6U);
  const std::uint32_t payload_size = readBe32(frame + 10U);
  if (payload_size > kMaxPayload ||
      size != kHeaderBytes + payload_size + kCrcBytes ||
      readBe32(frame + size - kCrcBytes) != crc32(frame, size - kCrcBytes)) {
    const char message[] = "invalid USB frame";
    (void)sendFrame(kError, sequence, reinterpret_cast<const std::uint8_t*>(message),
                    sizeof(message) - 1U);
    return;
  }
  if (kind == kGetBackup && sequence == 0U && payload_size >= 2U &&
      payload_size <= 31U) {
    const std::string_view id(reinterpret_cast<const char*>(frame + kHeaderBytes),
                              payload_size);
    if (!validId(id) || !sendBackup(id)) {
      const char message[] = "backup unavailable or image verification failed";
      (void)sendFrame(kError, 0U, reinterpret_cast<const std::uint8_t*>(message),
                      sizeof(message) - 1U);
    }
    return;
  }
  if (kind == kRestoreBegin || kind == kRestoreData || kind == kRestoreCommit) {
    const char message[] = "restore disabled: trusted catalog transaction is not integrated";
    (void)sendFrame(kError, sequence, reinterpret_cast<const std::uint8_t*>(message),
                    sizeof(message) - 1U);
    return;
  }
  const char message[] = "unsupported USB command";
  (void)sendFrame(kError, sequence, reinterpret_cast<const std::uint8_t*>(message),
                  sizeof(message) - 1U);
}

bool UsbBackupService::sendBackup(std::string_view project_id) noexcept {
  if (!worker_.tryAcquireExternalOperation()) return false;
  struct OperationGuard {
    EspIdfProjectCommandWorker& worker;
    ~OperationGuard() { worker.releaseExternalOperation(); }
  } operation_guard{worker_};

  InstalledProject project{};
  if (!projects_.find(project_id, project) ||
      !validId(project.identity.id) || !validVersion(project.identity.version) ||
      project.image_size < 4U || project.image_size > kMaxImageBytes ||
      (project.image_size & 3U) != 0U || !validDigest(project.image_sha256) ||
      project.storage_length < project.image_size || !project.image_verified) return false;

#if defined(AMIR_BOARD_OSPI)
  constexpr char board_variant[] = "ospi";
#else
  constexpr char board_variant[] = "qspi";
#endif
  std::array<char, 512> json{};
  const int header_length = std::snprintf(
      json.data(), json.size(),
      "{\"schema\":1,\"project_id\":\"%.*s\",\"version\":\"%.*s\","
      "\"board_variant\":\"%s\",\"image_size_bytes\":%lu,"
      "\"sha256\":\"%.*s\",\"image_format\":\"esp32-app-v1\","
      "\"minimum_manager_protocol\":1}",
      static_cast<int>(project.identity.id.size()), project.identity.id.data(),
      static_cast<int>(project.identity.version.size()), project.identity.version.data(),
      board_variant, static_cast<unsigned long>(project.image_size),
      static_cast<int>(project.image_sha256.size()), project.image_sha256.data());
  if (header_length <= 0 || static_cast<std::size_t>(header_length) >= json.size() ||
      header_length > 4096) return false;
  const std::uint32_t total_size = 12U + static_cast<std::uint32_t>(header_length) +
                                  project.image_size;
  if (total_size > kMaxBackupBytes) return false;

  // Verify the exact bytes read from the project pool before sending any data.
  mbedtls_sha256_context hash;
  mbedtls_sha256_init(&hash);
  bool valid = mbedtls_sha256_starts_ret(&hash, 0) == 0;
  std::array<std::uint8_t, 1024> image_chunk{};
  std::uint32_t verified = 0U;
  while (valid && verified < project.image_size) {
    const std::size_t count = std::min<std::size_t>(
        image_chunk.size(), project.image_size - verified);
    const auto result = images_.readChunk(project.storage_offset, verified,
                                          image_chunk.data(), count);
    valid = result.ok() &&
            mbedtls_sha256_update_ret(&hash, image_chunk.data(), count) == 0;
    verified += valid ? static_cast<std::uint32_t>(count) : 0U;
  }
  std::array<std::uint8_t, 32> digest{};
  valid = valid && mbedtls_sha256_finish_ret(&hash, digest.data()) == 0 &&
          digestMatches(digest.data(), project.image_sha256);
  mbedtls_sha256_free(&hash);
  if (!valid) return false;

  std::uint8_t size_bytes[4];
  writeBe32(size_bytes, total_size);
  if (!sendFrame(kBackupInfo, 0U, size_bytes, sizeof(size_bytes))) return false;

  std::array<std::uint8_t, kMaxPayload> payload{};
  const std::array<std::uint8_t, 12> prefix{{
      'A','M','I','R','B','K','P','1',
      static_cast<std::uint8_t>(static_cast<std::uint32_t>(header_length) >> 24U),
      static_cast<std::uint8_t>(static_cast<std::uint32_t>(header_length) >> 16U),
      static_cast<std::uint8_t>(static_cast<std::uint32_t>(header_length) >> 8U),
      static_cast<std::uint8_t>(header_length)}};
  std::uint32_t stream_offset = 0U;
  std::uint32_t sequence = 1U;
  while (stream_offset < total_size) {
    const std::size_t count = std::min<std::size_t>(
        payload.size(), total_size - stream_offset);
    for (std::size_t i = 0; i < count; ++i) {
      const std::uint32_t absolute = stream_offset + static_cast<std::uint32_t>(i);
      if (absolute < prefix.size()) payload[i] = prefix[absolute];
      else if (absolute < prefix.size() + static_cast<std::uint32_t>(header_length))
        payload[i] = static_cast<std::uint8_t>(json[absolute - prefix.size()]);
      else {
        const std::uint32_t image_offset = absolute -
            static_cast<std::uint32_t>(prefix.size() + header_length);
        const std::uint32_t chunk_base = image_offset & ~1023U;
        const std::size_t within = image_offset - chunk_base;
        const std::size_t take = std::min<std::size_t>(
            count - i, image_chunk.size() - within);
        if (within == 0U) {
          const auto result = images_.readChunk(project.storage_offset, chunk_base,
                                                image_chunk.data(),
                                                std::min<std::size_t>(
                                                    image_chunk.size(),
                                                    project.image_size - chunk_base));
          if (!result.ok()) return false;
        }
        const std::size_t copied = std::min<std::size_t>(
            take, project.image_size - image_offset);
        std::memcpy(payload.data() + i, image_chunk.data() + within, copied);
        i += copied - 1U;
      }
    }
    if (!sendFrame(kBackupData, sequence, payload.data(), count)) return false;
    std::array<std::uint8_t, kHeaderBytes + kMaxPayload + kCrcBytes> ack{};
    if (!readExact(ack.data(), kHeaderBytes)) return false;
    const std::uint32_t ack_payload = readBe32(ack.data() + 10U);
    if (ack_payload > kMaxPayload) return false;
    const std::size_t ack_size = kHeaderBytes + ack_payload + kCrcBytes;
    if (!readExact(ack.data() + kHeaderBytes, ack_payload + kCrcBytes) ||
        std::memcmp(ack.data(), "ABHU", 4U) != 0 || ack[4] != 1U ||
        ack[5] != kAck || readBe32(ack.data() + 6U) != sequence ||
        ack_payload != 0U ||
        readBe32(ack.data() + ack_size - kCrcBytes) != crc32(ack.data(), ack_size - kCrcBytes))
      return false;
    stream_offset += static_cast<std::uint32_t>(count);
    ++sequence;
  }
  return sendFrame(kBackupEnd, sequence, nullptr, 0U);
}

void UsbBackupService::run() noexcept {
  std::array<std::uint8_t, kHeaderBytes + kMaxPayload + kCrcBytes> frame{};
  for (;;) {
    if (!readExact(frame.data(), kHeaderBytes)) continue;
    if (std::memcmp(frame.data(), "ABHU", 4U) != 0 || frame[4] != 1U) continue;
    const std::uint32_t payload_size = readBe32(frame.data() + 10U);
    if (payload_size > kMaxPayload) continue;
    const std::size_t total = kHeaderBytes + payload_size + kCrcBytes;
    if (!readExact(frame.data() + kHeaderBytes, payload_size + kCrcBytes)) continue;
    handleFrame(frame.data(), total);
  }
}

}  // namespace amir::boot_hub
