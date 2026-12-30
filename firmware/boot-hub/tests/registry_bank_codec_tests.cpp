#include "registry_bank_codec.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

using namespace amir::boot_hub;
using namespace amir::boot_hub::registry_bank_codec;

namespace {
constexpr std::uint32_t kPartitionSize = 16U * 1024U * 1024U;

InstalledProject project(const char* id, std::uint32_t offset) {
  InstalledProject value;
  value.identity = {id, "Radio Project", "2.1.0"};
  value.image_size = 6000;
  value.image_sha256 = std::string(64, 'a');
  value.storage_offset = offset;
  value.storage_length = 8192;
  value.compatible_board_mask = 0x05;
  value.image_verified = true;
  value.state = ProjectState::Installed;
  value.is_default = true;
  return value;
}

void reseal(Bank& bank) {
  const auto* bytes = reinterpret_cast<const std::uint8_t*>(&bank);
  constexpr std::size_t start = offsetof(Bank, magic) + sizeof(std::uint32_t);
  bank.crc32 = crc32(bytes + start, offsetof(Bank, crc32) - start);
}

bool rejects(const Bank& bank) {
  std::vector<InstalledProject> decoded;
  return !decode(bank, decoded, kPartitionSize);
}
}  // namespace

int main() {
  static_assert(sizeof(Record) == 223U, "Persistent registry record layout changed");
  static_assert(offsetof(Bank, crc32) == 12U + 128U * sizeof(Record),
                "Persistent registry CRC offset changed");

  assert(compareSequence(7U, 7U) == SequenceOrder::Equal);
  // Registry records must not admit IDs that the smaller boot journal cannot store.
  auto too_long_id = project((std::string("a") + std::string(31, 'b')).c_str(), 0x10000U);
  Bank invalid_id_bank{};
  std::vector<InstalledProject> invalid_id_projects{too_long_id};
  assert(!encode(invalid_id_projects, 1U, kPartitionSize, invalid_id_bank));

  assert(compareSequence(8U, 7U) == SequenceOrder::FirstNewer);
  assert(compareSequence(7U, 8U) == SequenceOrder::SecondNewer);
  assert(compareSequence(0U, 0xFFFFFFFFU) == SequenceOrder::FirstNewer);
  assert(compareSequence(0xFFFFFFFFU, 0U) == SequenceOrder::SecondNewer);
  assert(compareSequence(0x80000000U, 0U) == SequenceOrder::Ambiguous);
  assert(compareSequence(0U, 0x80000000U) == SequenceOrder::Ambiguous);

  const char crc_input[] = "123456789";
  assert(crc32(reinterpret_cast<const std::uint8_t*>(crc_input), 9U) ==
         0xCBF43926U);

  std::vector<InstalledProject> source{project("radio", 64U * 1024U),
                                        project("tools", 80U * 1024U)};
  Bank bank{};
  assert(encode(source, 77U, kPartitionSize, bank));
  assert(bank.magic == kMagic && bank.version == kVersion);
  assert(bank.count == 2 && bank.sequence == 77U);
  // Match the bootloader's on-flash reader, which computes CRC from byte 4
  // (version) through the final record, excluding only the magic word.
  const auto* bank_bytes = reinterpret_cast<const std::uint8_t*>(&bank);
  constexpr std::size_t bootloader_crc_start = sizeof(std::uint32_t);
  assert(crc32(bank_bytes + bootloader_crc_start,
               offsetof(Bank, crc32) - bootloader_crc_start) == bank.crc32);

  std::vector<InstalledProject> decoded;
  assert(decode(bank, decoded, kPartitionSize));
  assert(decoded.size() == source.size());
  assert(decoded[0].identity.id == "radio");
  assert(decoded[0].identity.name == "Radio Project");
  assert(decoded[0].identity.version == "2.1.0");
  assert(decoded[0].image_sha256 == source[0].image_sha256);
  assert(decoded[0].image_size == 6000);
  assert(decoded[0].storage_offset == 64U * 1024U);
  assert(decoded[0].storage_length == 8192);
  assert(decoded[0].compatible_board_mask == 0x05);
  assert(decoded[0].image_verified && decoded[0].is_default);
  assert(decoded[1].identity.id == "tools");

  // Legacy flag representation remains readable in the current bank format.
  auto legacy = project("legacy", 96U * 1024U);
  legacy.compatible_board_mask = 0;
  legacy.image_verified = false;
  Bank legacy_bank{};
  assert(encode(std::vector<InstalledProject>{legacy}, 78U,
                kPartitionSize, legacy_bank));
  assert(decode(legacy_bank, decoded, kPartitionSize));
  assert(decoded.size() == 1 && decoded[0].is_default);
  assert(decoded[0].compatible_board_mask == 0 && !decoded[0].image_verified);

  std::vector<InstalledProject> empty;
  Bank empty_bank{};
  assert(encode(empty, 1, kPartitionSize, empty_bank));
  assert(decode(empty_bank, decoded, kPartitionSize) && decoded.empty());

  auto damaged = bank;
  damaged.records[0].image_size ^= 1U;
  assert(rejects(damaged));
  damaged = bank;
  damaged.magic ^= 1U;
  assert(rejects(damaged));
  damaged = bank;
  damaged.version++;
  assert(rejects(damaged));
  damaged = bank;
  damaged.count = static_cast<std::uint16_t>(kMaxProjects + 1U);
  assert(rejects(damaged));

  damaged = bank;
  std::memset(damaged.records[0].id, 'x', sizeof(damaged.records[0].id));
  reseal(damaged);
  assert(rejects(damaged));
  damaged = bank;
  std::memset(damaged.records[0].sha256, 'z', 64);
  damaged.records[0].sha256[64] = 0;
  reseal(damaged);
  assert(rejects(damaged));
  damaged = bank;
  damaged.records[0].flags |= 0x80U;
  reseal(damaged);
  assert(rejects(damaged));
  damaged = bank;
  damaged.records[0].state = 0xFFU;
  reseal(damaged);
  assert(rejects(damaged));
  damaged = bank;
  damaged.records[0].offset = 4096U;
  reseal(damaged);
  assert(rejects(damaged));
  damaged = bank;
  damaged.records[0].offset++;
  reseal(damaged);
  assert(rejects(damaged));
  damaged = bank;
  damaged.records[0].length++;
  reseal(damaged);
  assert(rejects(damaged));
  damaged = bank;
  damaged.records[0].image_size = 6001U;
  reseal(damaged);
  assert(rejects(damaged));
  damaged = bank;
  damaged.records[0].image_size = damaged.records[0].length + 1U;
  reseal(damaged);
  assert(rejects(damaged));
  damaged = bank;
  damaged.records[0].offset = kPartitionSize - 4096U;
  damaged.records[0].length = 8192U;
  reseal(damaged);
  assert(rejects(damaged));

  auto invalid = source;
  invalid[0].identity.id = std::string(48, 'i');
  assert(!encode(invalid, 1, kPartitionSize, empty_bank));
  // Failed preflight must not partially overwrite the caller's bank.
  Bank preserved{};
  assert(encode(source, 79U, kPartitionSize, preserved));
  const Bank preserved_before = preserved;
  invalid = source;
  invalid[1].identity.name.clear();
  assert(!encode(invalid, 80U, kPartitionSize, preserved));
  assert(std::memcmp(&preserved, &preserved_before, sizeof(Bank)) == 0);

  invalid = source;
  invalid[0].identity.id = "Bad-ID";
  assert(!encode(invalid, 1, kPartitionSize, empty_bank));
  invalid = source;
  invalid[0].identity.id = "bad-";
  assert(!encode(invalid, 1, kPartitionSize, empty_bank));
  invalid = source;
  invalid[0].identity.id = "bad id";
  assert(!encode(invalid, 1, kPartitionSize, empty_bank));
  invalid = source;
  invalid[0].identity.name.clear();
  assert(!encode(invalid, 1, kPartitionSize, empty_bank));
  invalid = source;
  invalid[0].identity.id = std::string("ab\0cd", 5);
  assert(!encode(invalid, 1, kPartitionSize, empty_bank));
  invalid = source;
  invalid[0].image_sha256 = "bad";
  assert(!encode(invalid, 1, kPartitionSize, empty_bank));
  invalid = source;
  invalid[0].image_size = 3U;
  assert(!encode(invalid, 1, kPartitionSize, empty_bank));
  invalid = source;
  invalid[0].image_size = 6001U;
  assert(!encode(invalid, 1, kPartitionSize, empty_bank));
  invalid = source;
  invalid[0].image_size = kMaximumImageBytes + 1U;
  invalid[0].storage_length = kMaximumImageBytes + 4096U;
  assert(!encode(invalid, 1, kPartitionSize, empty_bank));
  invalid = source;
  invalid[0].compatible_board_mask = 0x80U;
  assert(!encode(invalid, 1, kPartitionSize, empty_bank));
  invalid = source;
  invalid[0].identity.id = invalid[1].identity.id;
  assert(!encode(invalid, 1, kPartitionSize, empty_bank));
  invalid = source;
  invalid[1].storage_offset = invalid[0].storage_offset + 4096U;
  assert(!encode(invalid, 1, kPartitionSize, empty_bank));
  invalid = source;
  invalid[0].storage_offset = kPartitionSize;
  assert(!encode(invalid, 1, kPartitionSize, empty_bank));
  invalid = source;
  invalid.resize(kMaxProjects + 1U, source[0]);
  assert(!encode(invalid, 1, kPartitionSize, empty_bank));

  // Decode must not publish partial data when a later record is corrupt.
  damaged = bank;
  damaged.records[1].state = 0xFFU;
  reseal(damaged);
  decoded = source;
  assert(!decode(damaged, decoded, kPartitionSize));
  assert(decoded.size() == source.size() && decoded[0].identity.id == "radio");

  std::cout << "BOOT HUB registry bank codec tests passed\n";
}
