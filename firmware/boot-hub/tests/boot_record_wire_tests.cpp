#include "boot_record_wire.h"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>

static void refresh_crc(std::array<uint8_t, AMIR_BOOT_RECORD_WIRE_SIZE>& bytes) {
  const uint32_t crc = amir_boot_record_wire_crc32(
      bytes.data(), AMIR_BOOT_RECORD_WIRE_CRC_OFFSET);
  for (unsigned i = 0; i < 4; ++i)
    bytes[AMIR_BOOT_RECORD_WIRE_CRC_OFFSET + i] =
        static_cast<uint8_t>(crc >> (8u * i));
}

int main() {
  const char vector[] = "123456789";
  assert(amir_boot_record_wire_crc32(
             reinterpret_cast<const uint8_t *>(vector), 9) == 0xCBF43926u);
  assert(AMIR_BOOT_RECORD_WIRE_SIZE == 224u);
  assert((AMIR_BOOT_RECORD_WIRE_SIZE % 32u) == 0u);

  amir_boot_record_wire_t record{};
  record.sequence = 7;
  record.phase = AMIR_BOOT_PHASE_IDLE;
  record.launch_slot = AMIR_BOOT_RECORD_WIRE_EMPTY_SLOT;
  std::memcpy(record.preferred_project_id, "amir-edition", 13);

  std::array<uint8_t, AMIR_BOOT_RECORD_WIRE_SIZE> bytes{};
  assert(amir_boot_record_wire_encode(&record, bytes.data()) == AMIR_BOOT_WIRE_OK);
  amir_boot_record_wire_t decoded{};
  assert(amir_boot_record_wire_decode(bytes.data(), bytes.size(), &decoded) == AMIR_BOOT_WIRE_OK);
  assert(decoded.sequence == record.sequence);
  assert(std::strcmp(decoded.preferred_project_id, "amir-edition") == 0);
  // The boot journal stores project IDs in 32-byte NUL-terminated fields:
  // 31 canonical characters fit; 32 characters and noncanonical grammar do not.
  auto max_id_record = record;
  std::memset(max_id_record.preferred_project_id, 'a', 31U);
  max_id_record.preferred_project_id[31] = '\0';
  assert(amir_boot_record_wire_encode(&max_id_record, bytes.data()) == AMIR_BOOT_WIRE_OK);
  auto too_long_id_record = record;
  std::memset(too_long_id_record.preferred_project_id, 'a', 32U);
  assert(amir_boot_record_wire_encode(&too_long_id_record, bytes.data()) ==
         AMIR_BOOT_WIRE_INVALID_FIELD);
  auto noncanonical_id_record = record;
  std::memset(noncanonical_id_record.preferred_project_id, 0,
              AMIR_BOOT_PROJECT_ID_CAPACITY);
  std::memcpy(noncanonical_id_record.preferred_project_id, "bad_id", 7U);
  assert(amir_boot_record_wire_encode(&noncanonical_id_record, bytes.data()) ==
         AMIR_BOOT_WIRE_INVALID_FIELD);

  auto damaged = bytes;
  damaged[40] ^= 1u;
  assert(amir_boot_record_wire_decode(damaged.data(), damaged.size(), &decoded) == AMIR_BOOT_WIRE_BAD_CRC);
  assert(amir_boot_record_wire_decode(bytes.data(), bytes.size() - 1, &decoded) == AMIR_BOOT_WIRE_BAD_SIZE);

  auto bad_schema = bytes;
  bad_schema[4] = 1u;
  assert(amir_boot_record_wire_decode(bad_schema.data(), bad_schema.size(), &decoded) == AMIR_BOOT_WIRE_UNSUPPORTED_SCHEMA);

  auto bad_reserved = bytes;
  bad_reserved[216] = 1u;
  refresh_crc(bad_reserved);
  assert(amir_boot_record_wire_decode(bad_reserved.data(), bad_reserved.size(), &decoded) == AMIR_BOOT_WIRE_INVALID_FIELD);

  // Encode must reject a noncanonical ID with nonzero bytes after its NUL.
  auto noncanonical_record = record;
  noncanonical_record.preferred_project_id[13] = 'x';
  assert(amir_boot_record_wire_encode(&noncanonical_record, bytes.data()) == AMIR_BOOT_WIRE_INVALID_FIELD);

  // Decode must reject the same malformed padding even with a valid CRC.
  auto noncanonical_wire = bytes;
  // Restore a valid baseline before corrupting its ID padding.
  assert(amir_boot_record_wire_encode(&record, noncanonical_wire.data()) == AMIR_BOOT_WIRE_OK);
  noncanonical_wire[20 + 13] = 'x';
  refresh_crc(noncanonical_wire);
  assert(amir_boot_record_wire_decode(noncanonical_wire.data(), noncanonical_wire.size(), &decoded) == AMIR_BOOT_WIRE_INVALID_FIELD);

  record.phase = AMIR_BOOT_PHASE_REQUESTED;
  record.launch_slot = 0;
  std::memcpy(record.launch_request_project_id, "project-x", 10);
  assert(amir_boot_record_wire_encode(&record, bytes.data()) == AMIR_BOOT_WIRE_OK);
  assert(amir_boot_record_wire_decode(bytes.data(), bytes.size(), &decoded) == AMIR_BOOT_WIRE_OK);

  record.launch_slot = 1;
  assert(amir_boot_record_wire_encode(&record, bytes.data()) == AMIR_BOOT_WIRE_INVALID_FIELD);

  record.phase = AMIR_BOOT_PHASE_RUNNING;
  record.launch_slot = 0;
  std::memset(record.launch_request_project_id, 0, sizeof(record.launch_request_project_id));
  std::memcpy(record.running_project_id, "project-x", 10);
  assert(amir_boot_record_wire_encode(&record, bytes.data()) == AMIR_BOOT_WIRE_OK);

  // The shared transition helper consumes REQUESTED exactly once. Repeating
  // the operation is rejected, preventing a stale request from relaunching.
  record.phase = AMIR_BOOT_PHASE_REQUESTED;
  record.launch_slot = 0;
  std::memset(record.running_project_id, 0, sizeof(record.running_project_id));
  std::memcpy(record.launch_request_project_id, "project-x", 10);
  assert(amir_boot_record_mark_running(&record) == AMIR_BOOT_WIRE_OK);
  assert(record.phase == AMIR_BOOT_PHASE_RUNNING);
  assert(record.launch_slot == 0u);
  assert(record.launch_request_project_id[0] == '\0');
  assert(std::strcmp(record.running_project_id, "project-x") == 0);
  assert(amir_boot_record_mark_running(&record) == AMIR_BOOT_WIRE_INVALID_FIELD);
  assert(amir_boot_record_wire_encode(&record, bytes.data()) == AMIR_BOOT_WIRE_OK);

  assert(amir_boot_record_mark_return_manager(&record) == AMIR_BOOT_WIRE_OK);
  assert(record.phase == AMIR_BOOT_PHASE_RETURN_MANAGER);
  assert(record.launch_slot == AMIR_BOOT_RECORD_WIRE_EMPTY_SLOT);
  assert(amir_boot_record_mark_return_manager(&record) == AMIR_BOOT_WIRE_INVALID_FIELD);
  assert(amir_boot_record_wire_encode(&record, bytes.data()) == AMIR_BOOT_WIRE_OK);

  record.phase = AMIR_BOOT_PHASE_IDLE;
  std::memset(record.running_project_id, 0, sizeof(record.running_project_id));
  assert(amir_boot_record_wire_encode(&record, bytes.data()) == AMIR_BOOT_WIRE_OK);

  assert(amir_boot_sequence_compare(0u, UINT64_MAX) == 1);
  assert(amir_boot_sequence_compare(UINT64_MAX, 0u) == -1);
  assert(amir_boot_sequence_compare(42u, 42u) == 0);
  assert(amir_boot_sequence_compare(UINT64_C(1) << 63, 0u) == 2);

  // The shared ordering helper is also used by the C++ fixed-record adapter.
  assert(amir_boot_record_choose_by_sequence(9u, 8u, 0) ==
         AMIR_BOOT_RECORD_CHOICE_FIRST);
  assert(amir_boot_record_choose_by_sequence(8u, 9u, 0) ==
         AMIR_BOOT_RECORD_CHOICE_SECOND);
  assert(amir_boot_record_choose_by_sequence(42u, 42u, 1) ==
         AMIR_BOOT_RECORD_CHOICE_FIRST);
  assert(amir_boot_record_choose_by_sequence(42u, 42u, 0) ==
         AMIR_BOOT_RECORD_CHOICE_NONE);
  assert(amir_boot_record_choose_by_sequence(0u, UINT64_MAX, 0) ==
         AMIR_BOOT_RECORD_CHOICE_FIRST);
  assert(amir_boot_record_choose_by_sequence(UINT64_MAX, 0u, 0) ==
         AMIR_BOOT_RECORD_CHOICE_SECOND);
  assert(amir_boot_record_choose_by_sequence(UINT64_C(1) << 63, 0u, 1) ==
         AMIR_BOOT_RECORD_CHOICE_NONE);

  // The shared selector is the single ordering implementation used by
  // the host store and is available for a future bootloader integration.
  amir_boot_record_wire_t choice_first = decoded;
  amir_boot_record_wire_t choice_second = choice_first;
  choice_second.sequence = choice_first.sequence + 1u;
  assert(amir_boot_record_wire_choose(
             &choice_first, AMIR_BOOT_WIRE_OK,
             &choice_second, AMIR_BOOT_WIRE_OK) ==
         AMIR_BOOT_RECORD_CHOICE_SECOND);
  assert(amir_boot_record_wire_choose(
             &choice_first, AMIR_BOOT_WIRE_OK,
             &choice_second, AMIR_BOOT_WIRE_BAD_CRC) ==
         AMIR_BOOT_RECORD_CHOICE_FIRST);
  assert(amir_boot_record_wire_choose(
             &choice_first, AMIR_BOOT_WIRE_BAD_CRC,
             &choice_second, AMIR_BOOT_WIRE_OK) ==
         AMIR_BOOT_RECORD_CHOICE_SECOND);
  assert(amir_boot_record_wire_choose(
             &choice_first, AMIR_BOOT_WIRE_BAD_CRC,
             &choice_second, AMIR_BOOT_WIRE_BAD_CRC) ==
         AMIR_BOOT_RECORD_CHOICE_NONE);

  choice_second = choice_first;
  assert(amir_boot_record_wire_choose(
             &choice_first, AMIR_BOOT_WIRE_OK,
             &choice_second, AMIR_BOOT_WIRE_OK) ==
         AMIR_BOOT_RECORD_CHOICE_FIRST);
  std::memcpy(choice_second.preferred_project_id, "different", 10);
  assert(amir_boot_record_wire_choose(
             &choice_first, AMIR_BOOT_WIRE_OK,
             &choice_second, AMIR_BOOT_WIRE_OK) ==
         AMIR_BOOT_RECORD_CHOICE_NONE);

  // Sequence ordering must remain correct across uint64 wraparound.
  choice_first.sequence = 0u;
  choice_second = choice_first;
  choice_second.sequence = UINT64_MAX;
  assert(amir_boot_record_wire_choose(
             &choice_first, AMIR_BOOT_WIRE_OK,
             &choice_second, AMIR_BOOT_WIRE_OK) ==
         AMIR_BOOT_RECORD_CHOICE_FIRST);

  // A non-OK decode status and null record pointers are never eligible.
  assert(amir_boot_record_wire_choose(
             nullptr, AMIR_BOOT_WIRE_OK,
             &choice_second, AMIR_BOOT_WIRE_OK) ==
         AMIR_BOOT_RECORD_CHOICE_SECOND);
  assert(amir_boot_record_wire_choose(
             &choice_first, static_cast<amir_boot_wire_status_t>(255),
             &choice_second, AMIR_BOOT_WIRE_OK) ==
         AMIR_BOOT_RECORD_CHOICE_SECOND);

  choice_second = choice_first;
  choice_second.sequence += (UINT64_C(1) << 63);
  assert(amir_boot_record_wire_choose(
             &choice_first, AMIR_BOOT_WIRE_OK,
             &choice_second, AMIR_BOOT_WIRE_OK) ==
         AMIR_BOOT_RECORD_CHOICE_NONE);

  std::cout << "BOOT HUB shared wire codec tests passed\n";
}
