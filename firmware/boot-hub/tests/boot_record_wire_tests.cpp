#include "boot_record_wire.h"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>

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

  auto damaged = bytes;
  damaged[40] ^= 1u;
  assert(amir_boot_record_wire_decode(damaged.data(), damaged.size(), &decoded) == AMIR_BOOT_WIRE_BAD_CRC);
  assert(amir_boot_record_wire_decode(bytes.data(), bytes.size() - 1, &decoded) == AMIR_BOOT_WIRE_BAD_SIZE);

  auto bad_schema = bytes;
  bad_schema[4] = 1u;
  assert(amir_boot_record_wire_decode(bad_schema.data(), bad_schema.size(), &decoded) == AMIR_BOOT_WIRE_UNSUPPORTED_SCHEMA);

  auto bad_reserved = bytes;
  bad_reserved[216] = 1u;
  // CRC must be recomputed to exercise semantic reserved-byte validation.
  const uint32_t crc = amir_boot_record_wire_crc32(bad_reserved.data(), AMIR_BOOT_RECORD_WIRE_CRC_OFFSET);
  for (unsigned i = 0; i < 4; ++i) bad_reserved[220 + i] = static_cast<uint8_t>(crc >> (8u * i));
  assert(amir_boot_record_wire_decode(bad_reserved.data(), bad_reserved.size(), &decoded) == AMIR_BOOT_WIRE_INVALID_FIELD);

  record.phase = AMIR_BOOT_PHASE_REQUESTED;
  record.launch_slot = 0;
  std::memcpy(record.launch_request_project_id, "project-x", 10);
  assert(amir_boot_record_wire_encode(&record, bytes.data()) == AMIR_BOOT_WIRE_OK);
  assert(amir_boot_record_wire_decode(bytes.data(), bytes.size(), &decoded) == AMIR_BOOT_WIRE_OK);

  record.launch_slot = 1;
  assert(amir_boot_record_wire_encode(&record, bytes.data()) == AMIR_BOOT_WIRE_INVALID_FIELD);

  record.phase = AMIR_BOOT_PHASE_RUNNING;
  record.launch_slot = 0;
  record.launch_request_project_id[0] = '\0';
  std::memcpy(record.running_project_id, "project-x", 10);
  assert(amir_boot_record_wire_encode(&record, bytes.data()) == AMIR_BOOT_WIRE_OK);

  record.phase = AMIR_BOOT_PHASE_RETURN_MANAGER;
  record.launch_slot = AMIR_BOOT_RECORD_WIRE_EMPTY_SLOT;
  assert(amir_boot_record_wire_encode(&record, bytes.data()) == AMIR_BOOT_WIRE_OK);

  record.phase = AMIR_BOOT_PHASE_IDLE;
  record.running_project_id[0] = '\0';
  assert(amir_boot_record_wire_encode(&record, bytes.data()) == AMIR_BOOT_WIRE_OK);

  assert(amir_boot_sequence_compare(0u, UINT64_MAX) == 1);
  assert(amir_boot_sequence_compare(UINT64_MAX, 0u) == -1);
  assert(amir_boot_sequence_compare(42u, 42u) == 0);
  assert(amir_boot_sequence_compare(UINT64_C(1) << 63, 0u) == 2);

  std::cout << "BOOT HUB shared wire codec tests passed\n";
}
