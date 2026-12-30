#pragma once

#include "project_services.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace amir::boot_hub::registry_bank_codec {

constexpr std::uint32_t kEraseBlockSize = 4096U;
constexpr std::uint32_t kReservedBytes = 64U * 1024U;
constexpr std::uint32_t kBankSize = 32U * 1024U;
constexpr std::uint32_t kMaxProjects = 128U;
constexpr std::uint32_t kMaximumImageBytes = 6U * 1024U * 1024U;
constexpr std::uint32_t kMagic = 0x42524841U;  // "AHRB", little-endian.

enum class SequenceOrder : std::uint8_t {
  Equal, FirstNewer, SecondNewer, Ambiguous
};

// RFC-1982-style serial arithmetic. A half-range difference has no safe
// ordering and must fail closed instead of arbitrarily selecting a bank.
constexpr SequenceOrder compareSequence(std::uint32_t first,
                                         std::uint32_t second) noexcept {
  const std::uint32_t delta = first - second;
  if (delta == 0U) return SequenceOrder::Equal;
  if (delta == 0x80000000U) return SequenceOrder::Ambiguous;
  return delta < 0x80000000U
             ? SequenceOrder::FirstNewer
             : SequenceOrder::SecondNewer;
}
constexpr std::uint16_t kVersion = 2U;

// This packed wire format is shared by the ESP flash adapter and host tests.
// Keep field order and widths stable: deployed banks are persistent data.
struct __attribute__((packed)) Record {
  char id[48];
  char name[64];
  char version[32];
  char sha256[65];
  std::uint32_t image_size;
  std::uint32_t offset;
  std::uint32_t length;
  std::uint8_t state;
  std::uint8_t flags;
};

struct __attribute__((packed)) Bank {
  std::uint32_t magic;
  std::uint16_t version;
  std::uint16_t count;
  std::uint32_t sequence;
  Record records[kMaxProjects];
  std::uint32_t crc32;
};

static_assert(sizeof(Bank) <= kBankSize, "Registry bank exceeds reserved flash region");

std::uint32_t crc32(const std::uint8_t* data, std::size_t size) noexcept;
bool isValidProject(const InstalledProject& project,
                    std::uint32_t partition_size) noexcept;
bool decode(const Bank& bank, std::vector<InstalledProject>& output,
            std::uint32_t partition_size);
bool encode(const std::vector<InstalledProject>& projects,
            std::uint32_t sequence, std::uint32_t partition_size,
            Bank& output);

}  // namespace amir::boot_hub::registry_bank_codec
