#include "registry_bank_codec.hpp"

#include <cstddef>
#include <cstring>
#include <string>
#include <utility>

namespace amir::boot_hub::registry_bank_codec {
namespace {

bool validProjectId(const char* value, std::size_t capacity) noexcept {
  const void* terminator = std::memchr(value, 0, capacity);
  if (terminator == nullptr) return false;
  const auto length = static_cast<std::size_t>(
      static_cast<const char*>(terminator) - value);
  if (length < 2U || length > 31U || length >= capacity || value[length - 1U] == '-') return false;
  for (std::size_t i = 0; i < length; ++i) {
    const char ch = value[i];
    const bool alpha = ch >= 'a' && ch <= 'z';
    const bool digit = ch >= '0' && ch <= '9';
    if (!(alpha || digit || (ch == '-' && i != 0U))) return false;
  }
  return true;
}

bool validProjectId(std::string_view value) noexcept {
  if (value.size() < 2U || value.size() > 31U || value.back() == '-') return false;
  for (std::size_t i = 0; i < value.size(); ++i) {
    const char ch = value[i];
    const bool alpha = ch >= 'a' && ch <= 'z';
    const bool digit = ch >= '0' && ch <= '9';
    if (!(alpha || digit || (ch == '-' && i != 0U))) return false;
  }
  return true;
}

bool terminated(const char* value, std::size_t capacity) noexcept {
  return std::memchr(value, 0, capacity) != nullptr;
}

bool copyText(char* output, std::size_t capacity,
              const std::string& value) noexcept {
  if (value.size() >= capacity ||
      std::memchr(value.data(), 0, value.size()) != nullptr) return false;
  std::memset(output, 0, capacity);
  std::memcpy(output, value.data(), value.size());
  return true;
}

bool validRecord(const Record& record, std::uint32_t partition_size) noexcept {
  if (!validProjectId(record.id, sizeof(record.id)) ||
      !terminated(record.name, sizeof(record.name)) ||
      !terminated(record.version, sizeof(record.version)) ||
      !terminated(record.sha256, sizeof(record.sha256)) ||
      record.id[0] == 0 || record.name[0] == 0 || record.version[0] == 0 ||
      record.length == 0 || record.image_size < 4U ||
      record.image_size > kMaximumImageBytes ||
      (record.image_size & 3U) != 0U ||
      record.image_size > record.length ||
      record.offset < kReservedBytes ||
      record.offset % kEraseBlockSize != 0 ||
      record.length % kEraseBlockSize != 0 ||
      (record.flags & ~0x1FU) != 0 ||
      record.state > static_cast<std::uint8_t>(ProjectState::Invalid) ||
      static_cast<std::uint64_t>(record.offset) + record.length > partition_size) {
    return false;
  }
  for (std::size_t i = 0; i < 64U; ++i) {
    const char ch = record.sha256[i];
    if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') ||
          (ch >= 'A' && ch <= 'F'))) return false;
  }
  return true;
}

}  // namespace

std::uint32_t crc32(const std::uint8_t* data, std::size_t size) noexcept {
  std::uint32_t crc = 0xFFFFFFFFU;
  for (std::size_t i = 0; i < size; ++i) {
    crc ^= data[i];
    for (unsigned bit = 0; bit < 8; ++bit) {
      crc = (crc >> 1U) ^ (0xEDB88320U & (0U - (crc & 1U)));
    }
  }
  return ~crc;
}

bool isValidProject(const InstalledProject& project,
                    std::uint32_t partition_size) noexcept {
  constexpr std::size_t kIdCapacity = 48U;
  constexpr std::size_t kNameCapacity = 64U;
  constexpr std::size_t kVersionCapacity = 32U;
  if (project.identity.id.empty() || project.identity.id.size() >= kIdCapacity ||
      project.identity.name.empty() || project.identity.name.size() >= kNameCapacity ||
      project.identity.version.empty() || project.identity.version.size() >= kVersionCapacity ||
      !validProjectId(project.identity.id) ||
      std::memchr(project.identity.name.data(), 0, project.identity.name.size()) != nullptr ||
      std::memchr(project.identity.version.data(), 0, project.identity.version.size()) != nullptr ||
      project.image_sha256.size() != 64U || project.image_size < 4U ||
      project.image_size > kMaximumImageBytes || (project.image_size & 3U) != 0U ||
      (project.compatible_board_mask & ~0x07U) != 0 ||
      project.storage_length == 0 || project.image_size > project.storage_length ||
      project.storage_offset < kReservedBytes ||
      project.storage_offset % kEraseBlockSize != 0 ||
      project.storage_length % kEraseBlockSize != 0 ||
      static_cast<std::uint8_t>(project.state) >
          static_cast<std::uint8_t>(ProjectState::Invalid) ||
      static_cast<std::uint64_t>(project.storage_offset) +
          project.storage_length > partition_size) {
    return false;
  }
  for (const char ch : project.image_sha256) {
    if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') ||
          (ch >= 'A' && ch <= 'F'))) return false;
  }
  return true;
}

bool decode(const Bank& bank, std::vector<InstalledProject>& output,
            std::uint32_t partition_size) {
  if (bank.magic != kMagic || bank.version != kVersion ||
      bank.count > kMaxProjects) return false;

  const auto* bytes = reinterpret_cast<const std::uint8_t*>(&bank);
  constexpr std::size_t crc_offset = offsetof(Bank, magic) + sizeof(std::uint32_t);
  if (crc32(bytes + crc_offset, offsetof(Bank, crc32) - crc_offset) !=
      bank.crc32) return false;

  std::vector<InstalledProject> decoded;
  decoded.reserve(bank.count);
  for (std::size_t i = 0; i < bank.count; ++i) {
    const auto& record = bank.records[i];
    if (!validRecord(record, partition_size)) return false;

    for (const auto& previous : decoded) {
      if (previous.identity.id == record.id) return false;
      const std::uint64_t a0 = previous.storage_offset;
      const std::uint64_t a1 = a0 + previous.storage_length;
      const std::uint64_t b0 = record.offset;
      const std::uint64_t b1 = b0 + record.length;
      if (a0 < b1 && b0 < a1) return false;
    }

    InstalledProject project;
    project.identity.id = record.id;
    project.identity.name = record.name;
    project.identity.version = record.version;
    project.image_sha256 = record.sha256;
    project.image_size = record.image_size;
    project.storage_offset = record.offset;
    project.storage_length = record.length;
    project.compatible_board_mask =
        static_cast<std::uint8_t>((record.flags >> 1U) & 0x07U);
    project.image_verified = (record.flags & 0x10U) != 0;
    project.state = static_cast<ProjectState>(record.state);
    project.is_default = (record.flags & 1U) != 0;
    decoded.push_back(std::move(project));
  }

  output = std::move(decoded);
  return true;
}

bool encode(const std::vector<InstalledProject>& projects,
            std::uint32_t sequence, std::uint32_t partition_size,
            Bank& output) {
  if (projects.size() > kMaxProjects) return false;

  // Preflight the complete input before touching the caller's bank. A
  // rejected update must leave the previous in-memory image intact. Keep this
  // pass allocation-free: a 28 KiB temporary Bank on the ESP32 task stack is
  // unsafe.
  for (std::size_t i = 0; i < projects.size(); ++i) {
    const auto& project = projects[i];
    if (!isValidProject(project, partition_size)) return false;

    const std::uint64_t current_begin = project.storage_offset;
    const std::uint64_t current_end = current_begin + project.storage_length;
    for (std::size_t j = 0; j < i; ++j) {
      const auto& previous = projects[j];
      if (previous.identity.id == project.identity.id) return false;
      const std::uint64_t previous_begin = previous.storage_offset;
      const std::uint64_t previous_end =
          previous_begin + previous.storage_length;
      if (previous_begin < current_end && current_begin < previous_end) return false;
    }
  }

  std::memset(&output, 0, sizeof(output));
  output.magic = kMagic;
  output.version = kVersion;
  output.count = static_cast<std::uint16_t>(projects.size());
  output.sequence = sequence;

  for (std::size_t i = 0; i < projects.size(); ++i) {
    const auto& project = projects[i];
    auto& record = output.records[i];
    if (!copyText(record.id, sizeof(record.id), project.identity.id) ||
        !copyText(record.name, sizeof(record.name), project.identity.name) ||
        !copyText(record.version, sizeof(record.version), project.identity.version) ||
        !copyText(record.sha256, sizeof(record.sha256), project.image_sha256)) {
      return false;
    }
    record.image_size = project.image_size;
    record.offset = project.storage_offset;
    record.length = project.storage_length;
    record.state = static_cast<std::uint8_t>(project.state);
    record.flags = static_cast<std::uint8_t>(
        (project.is_default ? 1U : 0U) |
        ((project.compatible_board_mask & 0x07U) << 1U) |
        (project.image_verified ? 0x10U : 0U));
  }

  const auto* bytes = reinterpret_cast<const std::uint8_t*>(&output);
  constexpr std::size_t crc_offset = offsetof(Bank, magic) + sizeof(std::uint32_t);
  output.crc32 = crc32(bytes + crc_offset,
                       offsetof(Bank, crc32) - crc_offset);
  return true;
}

}  // namespace amir::boot_hub::registry_bank_codec
