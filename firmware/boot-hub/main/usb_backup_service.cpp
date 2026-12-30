#include "usb_backup_service.hpp"

#include "cJSON.h"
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
constexpr std::uint32_t kMaxImageBytes = 6U * 1024U * 1024U;
constexpr std::uint32_t kMaxBackupBytes = kMaxImageBytes + 4096U + 12U;
constexpr std::uint32_t kTaskStackBytes = 6144U;
constexpr std::size_t kBackupPrefixBytes = 12U;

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
bool equalDigest(std::string_view left, std::string_view right) {
  if (!validDigest(left) || !validDigest(right)) return false;
  for (std::size_t i = 0; i < left.size(); ++i) {
    char a = left[i], b = right[i];
    if (a >= 'A' && a <= 'F') a = static_cast<char>(a - 'A' + 'a');
    if (b >= 'A' && b <= 'F') b = static_cast<char>(b - 'A' + 'a');
    if (a != b) return false;
  }
  return true;
}
bool digestMatches(const std::uint8_t digest[32], std::string_view expected) {
  static constexpr char hex[] = "0123456789abcdef";
  if (!validDigest(expected)) return false;
  for (std::size_t i = 0; i < 32U; ++i) {
    char high = expected[i * 2U], low = expected[i * 2U + 1U];
    if (high >= 'A' && high <= 'F') high = static_cast<char>(high - 'A' + 'a');
    if (low >= 'A' && low <= 'F') low = static_cast<char>(low - 'A' + 'a');
    if (hex[digest[i] >> 4U] != high || hex[digest[i] & 0x0FU] != low)
      return false;
  }
  return true;
}
bool jsonInteger(const cJSON* item, std::uint32_t maximum,
                 std::uint32_t& output) {
  if (!cJSON_IsNumber(item) || item->valuedouble < 0.0 ||
      item->valuedouble > static_cast<double>(maximum) ||
      item->valuedouble != static_cast<double>(
          static_cast<std::uint32_t>(item->valuedouble))) return false;
  output = static_cast<std::uint32_t>(item->valuedouble);
  return true;
}
bool jsonString(const cJSON* item, std::string_view& output) {
  if (!cJSON_IsString(item) || item->valuestring == nullptr) return false;
  output = item->valuestring;
  return true;
}
bool hasExactUniqueKeys(const cJSON* object) {
  static constexpr const char* keys[] = {
      "schema", "project_id", "version", "board_variant",
      "image_size_bytes", "sha256", "image_format",
      "minimum_manager_protocol"};
  if (!cJSON_IsObject(object)) return false;
  std::size_t count = 0U;
  for (const cJSON* item = object->child; item != nullptr; item = item->next) {
    if (item->string == nullptr) return false;
    bool known = false;
    for (const char* key : keys) {
      if (std::strcmp(item->string, key) == 0) known = true;
    }
    if (!known) return false;
    for (const cJSON* prior = object->child; prior != item; prior = prior->next) {
      if (prior->string != nullptr &&
          std::strcmp(prior->string, item->string) == 0) return false;
    }
    ++count;
  }
  return count == (sizeof(keys) / sizeof(keys[0]));
}
}  // namespace

bool UsbBackupService::start() noexcept {
  if (started_) return true;
#if defined(CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG_ENABLED) && CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG_ENABLED
  ESP_LOGW(kTag, "USB Serial/JTAG is the active console; binary backup endpoint is disabled to prevent log/data interleaving.");
  return false;
#endif
  if (!usb_serial_jtag_is_driver_installed()) {
    usb_serial_jtag_driver_config_t config{2048U, 2048U};
    if (usb_serial_jtag_driver_install(&config) != ESP_OK) {
      ESP_LOGW(kTag, "USB Serial/JTAG driver install failed; backup transport disabled.");
      return false;
    }
  }
  const BaseType_t created = xTaskCreate(
      &UsbBackupService::taskEntry, "amir_usb_backup", kTaskStackBytes,
      this, 4U, nullptr);
  if (created != pdPASS) {
    ESP_LOGE(kTag, "USB backup task creation failed.");
    return false;
  }
  started_ = true;
  ESP_LOGI(kTag, "USB Serial/JTAG backup/restore endpoint ready.");
  return true;
}

OperationResult UsbBackupService::fetch(
    std::string_view, std::vector<std::uint8_t>& image) {
  image.clear();
  return {OperationCode::Unsupported,
          "USB restore uses the bounded streaming package source only."};
}

void UsbBackupService::taskEntry(void* context) {
  static_cast<UsbBackupService*>(context)->run();
  vTaskDelete(nullptr);
}

bool UsbBackupService::readExact(std::uint8_t* output,
                                 std::size_t size) noexcept {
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

bool UsbBackupService::readFrame(
    std::array<std::uint8_t, 1042>& frame,
    std::size_t& frame_size) noexcept {
  frame_size = 0U;
  if (!readExact(frame.data(), kHeaderBytes) ||
      std::memcmp(frame.data(), "ABHU", 4U) != 0 || frame[4] != 1U)
    return false;
  const std::uint32_t payload_size = readBe32(frame.data() + 10U);
  if (payload_size > kMaxPayload) return false;
  const std::size_t body_size = kHeaderBytes + payload_size;
  frame_size = body_size + kCrcBytes;
  if (!readExact(frame.data() + kHeaderBytes, payload_size + kCrcBytes) ||
      readBe32(frame.data() + body_size) != crc32(frame.data(), body_size))
    return false;
  return true;
}

bool UsbBackupService::sendFrame(std::uint8_t kind, std::uint32_t sequence,
                                 const std::uint8_t* payload,
                                 std::size_t size) noexcept {
  if (size > kMaxPayload || (size != 0U && payload == nullptr)) return false;
  auto& frame = tx_buffer_;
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

void UsbBackupService::sendError(std::uint32_t sequence,
                                 const char* message) noexcept {
  if (message == nullptr) message = "USB operation failed";
  const std::size_t length = std::min<std::size_t>(std::strlen(message), 200U);
  (void)sendFrame(kError, sequence,
                  reinterpret_cast<const std::uint8_t*>(message), length);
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
    sendError(sequence, "invalid USB frame");
    return;
  }
  if (kind == kGetBackup && sequence == 0U && payload_size >= 2U &&
      payload_size <= 31U) {
    const std::string_view id(reinterpret_cast<const char*>(frame + kHeaderBytes),
                              payload_size);
    if (!validId(id) || !sendBackup(id))
      sendError(0U, "backup unavailable, busy, or image verification failed");
    return;
  }
  if (kind == kRestoreBegin && sequence == 0U && payload_size == 4U) {
    if (!handleRestore(readBe32(frame + kHeaderBytes)))
      ESP_LOGW(kTag, "USB restore request rejected or interrupted.");
    return;
  }
  if (kind == kRestoreData || kind == kRestoreCommit || kind == kRestoreBegin) {
    sendError(sequence, "restore frame is out of sequence");
    return;
  }
  sendError(sequence, "unsupported USB command");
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
  bool valid = mbedtls_sha256_starts(&hash, 0) == 0;
  // Backup and restore are serialized by this single USB task. Reuse the
  // restore staging buffer here to keep the 1 KiB image chunk off the task stack.
  auto& image_chunk = restore_pending_image_;
  std::uint32_t verified = 0U;
  while (valid && verified < project.image_size) {
    const std::size_t count = std::min<std::size_t>(
        image_chunk.size(), project.image_size - verified);
    const auto result = images_.readChunk(project.storage_offset, verified,
                                          image_chunk.data(), count);
    valid = result.ok() &&
            mbedtls_sha256_update(&hash, image_chunk.data(), count) == 0;
    verified += valid ? static_cast<std::uint32_t>(count) : 0U;
  }
  std::array<std::uint8_t, 32> digest{};
  valid = valid && mbedtls_sha256_finish(&hash, digest.data()) == 0 &&
          digestMatches(digest.data(), project.image_sha256);
  mbedtls_sha256_free(&hash);
  if (!valid) return false;

  std::uint8_t size_bytes[4];
  writeBe32(size_bytes, total_size);
  if (!sendFrame(kBackupInfo, 0U, size_bytes, sizeof(size_bytes))) return false;

  // Reuse the receive frame buffer for outgoing payload assembly. sendFrame()
  // copies it into tx_buffer_ before the next ACK is read into frame_buffer_.
  auto& payload = frame_buffer_;
  const std::array<std::uint8_t, 12> prefix{{
      'A','M','I','R','B','K','P','1',
      static_cast<std::uint8_t>(static_cast<std::uint32_t>(header_length) >> 24U),
      static_cast<std::uint8_t>(static_cast<std::uint32_t>(header_length) >> 16U),
      static_cast<std::uint8_t>(static_cast<std::uint32_t>(header_length) >> 8U),
      static_cast<std::uint8_t>(header_length)}};
  std::uint32_t stream_offset = 0U;
  std::uint32_t sequence = 1U;
  // The AMIRBKP1 prefix and JSON metadata are not necessarily a multiple of
  // the image read-chunk size. Track the cached image chunk explicitly so the
  // first image byte cannot be copied from an uninitialized buffer when its
  // offset within the 1 KiB chunk is non-zero.
  std::uint32_t cached_image_chunk_base = UINT32_MAX;
  while (stream_offset < total_size) {
    const std::size_t count = std::min<std::size_t>(
        kMaxPayload, total_size - stream_offset);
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
        if (chunk_base != cached_image_chunk_base) {
          const std::size_t chunk_length = std::min<std::size_t>(
              image_chunk.size(), project.image_size - chunk_base);
          const auto result = images_.readChunk(
              project.storage_offset, chunk_base, image_chunk.data(),
              chunk_length);
          if (!result.ok()) return false;
          cached_image_chunk_base = chunk_base;
        }
        const std::size_t copied = std::min<std::size_t>(
            count - i, image_chunk.size() - within);
        std::memcpy(payload.data() + i, image_chunk.data() + within, copied);
        i += copied - 1U;
      }
    }
    if (!sendFrame(kBackupData, sequence, payload.data(), count)) return false;
    std::size_t ack_size = 0U;
    if (!readFrame(frame_buffer_, ack_size) || frame_buffer_[5] != kAck ||
        readBe32(frame_buffer_.data() + 6U) != sequence ||
        readBe32(frame_buffer_.data() + 10U) != 0U) return false;
    stream_offset += static_cast<std::uint32_t>(count);
    ++sequence;
  }
  return sendFrame(kBackupEnd, sequence, nullptr, 0U);
}

bool UsbBackupService::parseAndAuthorizeRestore(
    const std::uint8_t* metadata, std::size_t metadata_size,
    std::uint32_t total_size) noexcept {
  if (metadata == nullptr || metadata_size == 0U || metadata_size > 4096U)
    return false;
  const char* parse_end = nullptr;
  cJSON* root = cJSON_ParseWithLengthOpts(
      reinterpret_cast<const char*>(metadata), metadata_size, &parse_end, false);
  const char* const metadata_end =
      reinterpret_cast<const char*>(metadata) + metadata_size;
  while (parse_end != nullptr && parse_end < metadata_end &&
         (*parse_end == ' ' || *parse_end == '\t' ||
          *parse_end == '\r' || *parse_end == '\n')) ++parse_end;
  if (root == nullptr || parse_end != metadata_end || !hasExactUniqueKeys(root)) {
    if (root != nullptr) cJSON_Delete(root);
    return false;
  }
  const cJSON* schema_item = cJSON_GetObjectItemCaseSensitive(root, "schema");
  const cJSON* size_item = cJSON_GetObjectItemCaseSensitive(root, "image_size_bytes");
  const cJSON* protocol_item =
      cJSON_GetObjectItemCaseSensitive(root, "minimum_manager_protocol");
  std::uint32_t schema = 0U, image_size = 0U, minimum_protocol = 0U;
  std::string_view id, version, board, digest, format;
  bool valid = jsonInteger(schema_item, 1U, schema) && schema == 1U &&
      jsonInteger(size_item, kMaxImageBytes, image_size) &&
      image_size >= 4U && (image_size & 3U) == 0U &&
      jsonInteger(protocol_item, 65535U, minimum_protocol) &&
      minimum_protocol <= 1U &&
      jsonString(cJSON_GetObjectItemCaseSensitive(root, "project_id"), id) &&
      jsonString(cJSON_GetObjectItemCaseSensitive(root, "version"), version) &&
      jsonString(cJSON_GetObjectItemCaseSensitive(root, "board_variant"), board) &&
      jsonString(cJSON_GetObjectItemCaseSensitive(root, "sha256"), digest) &&
      jsonString(cJSON_GetObjectItemCaseSensitive(root, "image_format"), format) &&
      validId(id) && validVersion(version) && validDigest(digest) &&
      format == "esp32-app-v1";
#if defined(AMIR_BOARD_OSPI)
  valid = valid && board == "ospi";
  constexpr std::uint8_t board_mask = CatalogBoardOspi;
#else
  valid = valid && board == "qspi";
  constexpr std::uint8_t board_mask = CatalogBoardQspi;
#endif
  if (valid) {
    const std::uint64_t expected_total =
        static_cast<std::uint64_t>(kBackupPrefixBytes) + metadata_size + image_size;
    valid = expected_total == total_size;
  }

  PackageManifest trusted_package{};
  if (valid) {
    valid = catalog_.find(id, trusted_package) &&
        trusted_package.identity.id == id &&
        trusted_package.identity.version == version &&
        trusted_package.image_size == image_size &&
        equalDigest(trusted_package.image_sha256, digest) &&
        (trusted_package.compatible_board_mask & board_mask) != 0U;
  }
  cJSON_Delete(root);
  if (valid) {
    restore_manifest_ = trusted_package;
    restore_expected_size_ = image_size;
    restore_total_size_ = total_size;
    restore_active_ = true;
  }
  return valid;
}

bool UsbBackupService::handleRestore(std::uint32_t total_size) noexcept {
  if (total_size < kBackupPrefixBytes + 5U ||
      total_size > kMaxBackupBytes) {
    sendError(0U, "restore envelope length is outside supported bounds");
    return false;
  }
  if (!worker_.tryAcquireExternalOperation()) {
    sendError(0U, "project manager is busy");
    return false;
  }
  struct OperationGuard {
    EspIdfProjectCommandWorker& worker;
    ~OperationGuard() { worker.releaseExternalOperation(); }
  } operation_guard{worker_};

  restore_active_ = false;
  restore_expected_size_ = 0U;
  restore_total_size_ = total_size;
  restore_next_sequence_ = 1U;
  restore_commit_sequence_ = 0U;
  restore_envelope_bytes_ = 0U;
  restore_pending_size_ = 0U;
  if (!sendFrame(kAck, 0U, nullptr, 0U)) return false;

  restore_metadata_.fill(0U);
  std::size_t metadata_size = 0U;
  std::size_t metadata_target = kBackupPrefixBytes;
  std::size_t frame_size = 0U;
  while (metadata_size < metadata_target) {
    if (!readFrame(frame_buffer_, frame_size) || frame_buffer_[5] != kRestoreData ||
        readBe32(frame_buffer_.data() + 6U) != restore_next_sequence_) {
      sendError(restore_next_sequence_, "restore data frame is invalid or out of order");
      return false;
    }
    const std::uint32_t payload_size = readBe32(frame_buffer_.data() + 10U);
    if (payload_size == 0U ||
        restore_envelope_bytes_ + payload_size > total_size) {
      sendError(restore_next_sequence_, "restore data length is invalid");
      return false;
    }
    const std::uint8_t* payload = frame_buffer_.data() + kHeaderBytes;
    std::size_t cursor = 0U;
    if (metadata_size < kBackupPrefixBytes) {
      const std::size_t prefix_count = std::min<std::size_t>(
          kBackupPrefixBytes - metadata_size, payload_size);
      std::memcpy(restore_metadata_.data() + metadata_size, payload, prefix_count);
      metadata_size += prefix_count;
      cursor += prefix_count;
    }
    const std::uint32_t acknowledged = restore_next_sequence_++;
    restore_envelope_bytes_ += payload_size;
    if (metadata_size == kBackupPrefixBytes &&
        metadata_target == kBackupPrefixBytes) {
      if (std::memcmp(restore_metadata_.data(), "AMIRBKP1", 8U) != 0) {
        sendError(acknowledged, "backup envelope magic is invalid");
        return false;
      }
      const std::uint32_t header_size = readBe32(restore_metadata_.data() + 8U);
      if (header_size == 0U || header_size > 4096U) {
        sendError(acknowledged, "backup metadata length is invalid");
        return false;
      }
      metadata_target = kBackupPrefixBytes + header_size;
    }
    if (metadata_size >= kBackupPrefixBytes &&
        metadata_size < metadata_target && cursor < payload_size) {
      const std::size_t header_count = std::min<std::size_t>(
          metadata_target - metadata_size, payload_size - cursor);
      std::memcpy(restore_metadata_.data() + metadata_size, payload + cursor, header_count);
      metadata_size += header_count;
      cursor += header_count;
    }
    if (cursor < payload_size) {
      restore_pending_size_ = payload_size - cursor;
      if (restore_pending_size_ > restore_pending_image_.size()) {
        sendError(acknowledged, "restore metadata frame overflow");
        return false;
      }
      std::memcpy(restore_pending_image_.data(), payload + cursor,
                  restore_pending_size_);
    }
    if (!sendFrame(kAck, acknowledged, nullptr, 0U)) return false;
  }

  if (!parseAndAuthorizeRestore(restore_metadata_.data() + kBackupPrefixBytes,
                                metadata_target - kBackupPrefixBytes,
                                total_size)) {
    sendError(restore_next_sequence_ - 1U,
              "backup does not match the currently trusted signed catalog");
    return false;
  }
  if (restore_pending_size_ > restore_expected_size_) {
    sendError(restore_next_sequence_ - 1U, "backup contains excess image bytes");
    restore_active_ = false;
    return false;
  }

  OperationResult result = restore_installer_.restore(restore_manifest_);

  const std::uint32_t commit_sequence = restore_commit_sequence_;
  restore_active_ = false;
  restore_pending_size_ = 0U;
  if (!result.ok()) {
    sendError(commit_sequence == 0U ? restore_next_sequence_ : commit_sequence,
              result.message.c_str());
    return false;
  }
  if (commit_sequence == 0U ||
      !sendFrame(kAck, commit_sequence, nullptr, 0U)) return false;
  ESP_LOGI(kTag, "Trusted backup restore committed through installer: %s",
           restore_manifest_.identity.id.c_str());
  return true;
}

OperationResult UsbBackupService::fetchChunks(
    std::string_view, IPackageChunkSink& sink) {
  if (!restore_active_ || restore_expected_size_ == 0U)
    return {OperationCode::PolicyRejected, "No authenticated USB restore is active."};
  std::uint32_t received = 0U;
  if (restore_pending_size_ != 0U) {
    auto result = sink.consume(restore_pending_image_.data(), restore_pending_size_);
    if (!result.ok()) return result;
    received = static_cast<std::uint32_t>(restore_pending_size_);
    restore_pending_size_ = 0U;
  }
  std::size_t frame_size = 0U;
  while (received < restore_expected_size_) {
    if (!readFrame(frame_buffer_, frame_size) || frame_buffer_[5] != kRestoreData ||
        readBe32(frame_buffer_.data() + 6U) != restore_next_sequence_) {
      sendError(restore_next_sequence_, "restore image stream is invalid or out of order");
      return {OperationCode::InvalidPackage, "USB restore image stream is invalid."};
    }
    const std::uint32_t payload_size = readBe32(frame_buffer_.data() + 10U);
    const std::uint32_t remaining_envelope = restore_total_size_ - restore_envelope_bytes_;
    const std::uint32_t expected_frame = std::min<std::uint32_t>(
        static_cast<std::uint32_t>(kMaxPayload), remaining_envelope);
    if (payload_size == 0U || payload_size != expected_frame ||
        payload_size > restore_expected_size_ - received) {
      sendError(restore_next_sequence_, "restore image frame length is inconsistent");
      return {OperationCode::InvalidPackage, "USB restore frame length is invalid."};
    }
    auto result = sink.consume(frame_buffer_.data() + kHeaderBytes, payload_size);
    if (!result.ok()) {
      sendError(restore_next_sequence_, result.message.c_str());
      return result;
    }
    restore_envelope_bytes_ += payload_size;
    received += payload_size;
    const std::uint32_t acknowledged = restore_next_sequence_++;
    if (!sendFrame(kAck, acknowledged, nullptr, 0U))
      return {OperationCode::StorageUnavailable, "USB restore acknowledgement failed."};
  }
  if (restore_envelope_bytes_ != restore_total_size_) {
    sendError(restore_next_sequence_, "restore envelope length does not match image stream");
    return {OperationCode::InvalidPackage, "USB restore envelope length is inconsistent."};
  }
  if (!readFrame(frame_buffer_, frame_size) || frame_buffer_[5] != kRestoreCommit ||
      readBe32(frame_buffer_.data() + 6U) != restore_next_sequence_ ||
      readBe32(frame_buffer_.data() + 10U) != 0U) {
    sendError(restore_next_sequence_, "restore commit frame is missing or invalid");
    return {OperationCode::InvalidPackage, "USB restore commit frame is invalid."};
  }
  restore_commit_sequence_ = restore_next_sequence_;
  return {OperationCode::Ok, "Authenticated USB image stream received."};
}

void UsbBackupService::run() noexcept {
  std::size_t frame_size = 0U;
  UBaseType_t last_reported_free = 0U;
  for (;;) {
    if (!readFrame(frame_buffer_, frame_size)) continue;
    handleFrame(frame_buffer_.data(), frame_size);

    // ESP-IDF reports this watermark in bytes. Report only a new low-water
    // mark after real USB traffic, avoiding a monitoring task or idle log loop.
    const UBaseType_t free_stack_bytes = uxTaskGetStackHighWaterMark(nullptr);
    if (last_reported_free == 0U ||
        free_stack_bytes + 128U < last_reported_free) {
      ESP_LOGI(kTag, "USB task stack high-water: %u bytes free",
               static_cast<unsigned>(free_stack_bytes));
      if (free_stack_bytes < 512U) {
        ESP_LOGW(kTag, "USB task stack margin is below 512 bytes.");
      }
      last_reported_free = free_stack_bytes;
    }
  }
}

}  // namespace amir::boot_hub
