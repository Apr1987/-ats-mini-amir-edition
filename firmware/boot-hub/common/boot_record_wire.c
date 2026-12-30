#include "boot_record_wire.h"

#include <string.h>

static const uint8_t k_magic[4] = {'A', 'B', 'H', '2'};

static void put16(uint8_t *p, uint16_t v) {
  p[0] = (uint8_t)v;
  p[1] = (uint8_t)(v >> 8);
}
static void put32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)v;
  p[1] = (uint8_t)(v >> 8);
  p[2] = (uint8_t)(v >> 16);
  p[3] = (uint8_t)(v >> 24);
}
static void put64(uint8_t *p, uint64_t v) {
  unsigned i;
  for (i = 0; i < 8; ++i) p[i] = (uint8_t)(v >> (8u * i));
}
static uint16_t get16(const uint8_t *p) {
  return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static uint32_t get32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t get64(const uint8_t *p) {
  uint64_t v = 0;
  unsigned i;
  for (i = 0; i < 8; ++i) v |= (uint64_t)p[i] << (8u * i);
  return v;
}

uint32_t amir_boot_record_wire_crc32(const uint8_t *data, size_t size) {
  uint32_t crc = 0xFFFFFFFFu;
  size_t i;
  unsigned bit;
  if (data == NULL && size != 0u) return 0u;
  for (i = 0; i < size; ++i) {
    crc ^= data[i];
    for (bit = 0; bit < 8; ++bit)
      crc = (crc >> 1) ^ ((crc & 1u) ? 0xEDB88320u : 0u);
  }
  return ~crc;
}

/* IDs have one canonical wire representation: a terminator followed only by
 * zero padding. Enforce it in both encode and decode paths. */
static int valid_id(const char id[AMIR_BOOT_PROJECT_ID_CAPACITY]) {
  size_t i;
  int terminated = 0;
  if (id == NULL) return 0;
  for (i = 0; i < AMIR_BOOT_PROJECT_ID_CAPACITY; ++i) {
    const unsigned char c = (unsigned char)id[i];
    if (terminated) {
      if (c != 0u) return 0;
      continue;
    }
    if (c == 0u) {
      if (i != 0U && (i < 2U || id[i - 1U] == '-')) return 0;
      terminated = 1;
      continue;
    }
    const int alpha = c >= 'a' && c <= 'z';
    const int digit = c >= '0' && c <= '9';
    if (!(alpha || digit || (c == '-' && i != 0U))) return 0;
  }
  return terminated;
}

static int id_empty(const char id[AMIR_BOOT_PROJECT_ID_CAPACITY]) {
  return id[0] == '\0';
}

static int valid_phase(const amir_boot_record_wire_t *r) {
  if (r->reserved[0] != 0u || r->reserved[1] != 0u) return 0;
  switch (r->phase) {
    case AMIR_BOOT_PHASE_IDLE:
      return r->launch_slot == AMIR_BOOT_RECORD_WIRE_EMPTY_SLOT &&
             id_empty(r->launch_request_project_id) &&
             id_empty(r->running_project_id);
    case AMIR_BOOT_PHASE_REQUESTED:
      return r->launch_slot == 0u &&
             !id_empty(r->launch_request_project_id) &&
             id_empty(r->running_project_id);
    case AMIR_BOOT_PHASE_RUNNING:
      return r->launch_slot == 0u &&
             id_empty(r->launch_request_project_id) &&
             !id_empty(r->running_project_id);
    case AMIR_BOOT_PHASE_RETURN_MANAGER:
      return r->launch_slot == AMIR_BOOT_RECORD_WIRE_EMPTY_SLOT &&
             id_empty(r->launch_request_project_id) &&
             !id_empty(r->running_project_id);
    default:
      return 0;
  }
}

amir_boot_wire_status_t amir_boot_record_wire_encode(
    const amir_boot_record_wire_t *r,
    uint8_t out[AMIR_BOOT_RECORD_WIRE_SIZE]) {
  const char *ids[6];
  size_t i;
  if (r == NULL || out == NULL) return AMIR_BOOT_WIRE_BAD_ARGUMENT;
  ids[0] = r->preferred_project_id;
  ids[1] = r->last_known_good_project_id;
  ids[2] = r->launch_request_project_id;
  ids[3] = r->running_project_id;
  ids[4] = r->fault_project_id;
  ids[5] = r->unhealthy_project_id;
  for (i = 0; i < 6; ++i)
    if (!valid_id(ids[i])) return AMIR_BOOT_WIRE_INVALID_FIELD;
  if (!valid_phase(r)) return AMIR_BOOT_WIRE_INVALID_FIELD;

  memset(out, 0, AMIR_BOOT_RECORD_WIRE_SIZE);
  memcpy(out, k_magic, sizeof(k_magic));
  put16(out + 4, AMIR_BOOT_RECORD_WIRE_SCHEMA);
  put16(out + 6, AMIR_BOOT_RECORD_WIRE_SIZE);
  put64(out + 8, r->sequence);
  out[16] = r->phase;
  out[17] = r->launch_slot;
  memcpy(out + 20, r->preferred_project_id, AMIR_BOOT_PROJECT_ID_CAPACITY);
  memcpy(out + 52, r->last_known_good_project_id, AMIR_BOOT_PROJECT_ID_CAPACITY);
  memcpy(out + 84, r->launch_request_project_id, AMIR_BOOT_PROJECT_ID_CAPACITY);
  memcpy(out + 116, r->running_project_id, AMIR_BOOT_PROJECT_ID_CAPACITY);
  memcpy(out + 148, r->fault_project_id, AMIR_BOOT_PROJECT_ID_CAPACITY);
  memcpy(out + 180, r->unhealthy_project_id, AMIR_BOOT_PROJECT_ID_CAPACITY);
  put32(out + 212, r->consecutive_fault_count);
  put32(out + AMIR_BOOT_RECORD_WIRE_CRC_OFFSET,
        amir_boot_record_wire_crc32(out, AMIR_BOOT_RECORD_WIRE_CRC_OFFSET));
  return AMIR_BOOT_WIRE_OK;
}

amir_boot_wire_status_t amir_boot_record_wire_decode(
    const uint8_t *bytes, size_t size, amir_boot_record_wire_t *out) {
  const char *ids[6];
  size_t i;
  if (bytes == NULL || out == NULL) return AMIR_BOOT_WIRE_BAD_ARGUMENT;
  if (size != AMIR_BOOT_RECORD_WIRE_SIZE) return AMIR_BOOT_WIRE_BAD_SIZE;
  if (memcmp(bytes, k_magic, sizeof(k_magic)) != 0)
    return AMIR_BOOT_WIRE_BAD_MAGIC;
  if (get16(bytes + 4) != AMIR_BOOT_RECORD_WIRE_SCHEMA ||
      get16(bytes + 6) != AMIR_BOOT_RECORD_WIRE_SIZE)
    return AMIR_BOOT_WIRE_UNSUPPORTED_SCHEMA;
  if (get32(bytes + AMIR_BOOT_RECORD_WIRE_CRC_OFFSET) !=
      amir_boot_record_wire_crc32(bytes, AMIR_BOOT_RECORD_WIRE_CRC_OFFSET))
    return AMIR_BOOT_WIRE_BAD_CRC;
  if (bytes[18] != 0u || bytes[19] != 0u ||
      get32(bytes + 216) != 0u)
    return AMIR_BOOT_WIRE_INVALID_FIELD;

  memset(out, 0, sizeof(*out));
  out->sequence = get64(bytes + 8);
  out->phase = bytes[16];
  out->launch_slot = bytes[17];
  memcpy(out->preferred_project_id, bytes + 20, AMIR_BOOT_PROJECT_ID_CAPACITY);
  memcpy(out->last_known_good_project_id, bytes + 52, AMIR_BOOT_PROJECT_ID_CAPACITY);
  memcpy(out->launch_request_project_id, bytes + 84, AMIR_BOOT_PROJECT_ID_CAPACITY);
  memcpy(out->running_project_id, bytes + 116, AMIR_BOOT_PROJECT_ID_CAPACITY);
  memcpy(out->fault_project_id, bytes + 148, AMIR_BOOT_PROJECT_ID_CAPACITY);
  memcpy(out->unhealthy_project_id, bytes + 180, AMIR_BOOT_PROJECT_ID_CAPACITY);
  out->consecutive_fault_count = get32(bytes + 212);

  ids[0] = out->preferred_project_id;
  ids[1] = out->last_known_good_project_id;
  ids[2] = out->launch_request_project_id;
  ids[3] = out->running_project_id;
  ids[4] = out->fault_project_id;
  ids[5] = out->unhealthy_project_id;
  for (i = 0; i < 6; ++i)
    if (!valid_id(ids[i])) return AMIR_BOOT_WIRE_INVALID_FIELD;

  if (!valid_phase(out)) return AMIR_BOOT_WIRE_INVALID_FIELD;
  return AMIR_BOOT_WIRE_OK;
}

amir_boot_wire_status_t amir_boot_record_mark_running(
    amir_boot_record_wire_t *record) {
  const char *ids[6];
  size_t i;
  if (record == NULL) return AMIR_BOOT_WIRE_BAD_ARGUMENT;
  ids[0] = record->preferred_project_id;
  ids[1] = record->last_known_good_project_id;
  ids[2] = record->launch_request_project_id;
  ids[3] = record->running_project_id;
  ids[4] = record->fault_project_id;
  ids[5] = record->unhealthy_project_id;
  for (i = 0; i < 6; ++i)
    if (!valid_id(ids[i])) return AMIR_BOOT_WIRE_INVALID_FIELD;
  if (record->phase != AMIR_BOOT_PHASE_REQUESTED ||
      record->launch_slot != 0u ||
      id_empty(record->launch_request_project_id) ||
      !id_empty(record->running_project_id) ||
      record->reserved[0] != 0u || record->reserved[1] != 0u)
    return AMIR_BOOT_WIRE_INVALID_FIELD;

  memcpy(record->running_project_id, record->launch_request_project_id,
         AMIR_BOOT_PROJECT_ID_CAPACITY);
  memset(record->launch_request_project_id, 0,
         AMIR_BOOT_PROJECT_ID_CAPACITY);
  record->phase = AMIR_BOOT_PHASE_RUNNING;
  return AMIR_BOOT_WIRE_OK;
}

amir_boot_wire_status_t amir_boot_record_mark_return_manager(
    amir_boot_record_wire_t *record) {
  const char *ids[6];
  size_t i;
  if (record == NULL) return AMIR_BOOT_WIRE_BAD_ARGUMENT;
  ids[0] = record->preferred_project_id;
  ids[1] = record->last_known_good_project_id;
  ids[2] = record->launch_request_project_id;
  ids[3] = record->running_project_id;
  ids[4] = record->fault_project_id;
  ids[5] = record->unhealthy_project_id;
  for (i = 0; i < 6; ++i)
    if (!valid_id(ids[i])) return AMIR_BOOT_WIRE_INVALID_FIELD;
  if (record->phase != AMIR_BOOT_PHASE_RUNNING ||
      record->launch_slot != 0u ||
      !id_empty(record->launch_request_project_id) ||
      id_empty(record->running_project_id) ||
      record->reserved[0] != 0u || record->reserved[1] != 0u)
    return AMIR_BOOT_WIRE_INVALID_FIELD;

  record->phase = AMIR_BOOT_PHASE_RETURN_MANAGER;
  record->launch_slot = AMIR_BOOT_RECORD_WIRE_EMPTY_SLOT;
  return AMIR_BOOT_WIRE_OK;
}

static int same_record(const amir_boot_record_wire_t *a,
                       const amir_boot_record_wire_t *b) {
  return a->sequence == b->sequence && a->phase == b->phase &&
         a->launch_slot == b->launch_slot &&
         a->reserved[0] == b->reserved[0] &&
         a->reserved[1] == b->reserved[1] &&
         memcmp(a->preferred_project_id, b->preferred_project_id,
                AMIR_BOOT_PROJECT_ID_CAPACITY) == 0 &&
         memcmp(a->last_known_good_project_id,
                b->last_known_good_project_id,
                AMIR_BOOT_PROJECT_ID_CAPACITY) == 0 &&
         memcmp(a->launch_request_project_id, b->launch_request_project_id,
                AMIR_BOOT_PROJECT_ID_CAPACITY) == 0 &&
         memcmp(a->running_project_id, b->running_project_id,
                AMIR_BOOT_PROJECT_ID_CAPACITY) == 0 &&
         memcmp(a->fault_project_id, b->fault_project_id,
                AMIR_BOOT_PROJECT_ID_CAPACITY) == 0 &&
         memcmp(a->unhealthy_project_id, b->unhealthy_project_id,
                AMIR_BOOT_PROJECT_ID_CAPACITY) == 0 &&
         a->consecutive_fault_count == b->consecutive_fault_count;
}

amir_boot_record_choice_t amir_boot_record_choose_by_sequence(
    uint64_t first_sequence, uint64_t second_sequence, int records_equal) {
  const int order = amir_boot_sequence_compare(first_sequence, second_sequence);
  if (order == 0)
    return records_equal ? AMIR_BOOT_RECORD_CHOICE_FIRST
                         : AMIR_BOOT_RECORD_CHOICE_NONE;
  if (order == 2) return AMIR_BOOT_RECORD_CHOICE_NONE;
  return order > 0 ? AMIR_BOOT_RECORD_CHOICE_FIRST
                   : AMIR_BOOT_RECORD_CHOICE_SECOND;
}

amir_boot_record_choice_t amir_boot_record_wire_choose(
    const amir_boot_record_wire_t *first, amir_boot_wire_status_t first_status,
    const amir_boot_record_wire_t *second, amir_boot_wire_status_t second_status) {
  const int first_valid = first != NULL && first_status == AMIR_BOOT_WIRE_OK;
  const int second_valid = second != NULL && second_status == AMIR_BOOT_WIRE_OK;

  if (first_valid && !second_valid) return AMIR_BOOT_RECORD_CHOICE_FIRST;
  if (!first_valid && second_valid) return AMIR_BOOT_RECORD_CHOICE_SECOND;
  if (!first_valid && !second_valid) return AMIR_BOOT_RECORD_CHOICE_NONE;

  return amir_boot_record_choose_by_sequence(
      first->sequence, second->sequence, same_record(first, second));
}

int amir_boot_sequence_compare(uint64_t a, uint64_t b) {
  const uint64_t delta = a - b;
  if (delta == 0u) return 0;
  if (delta == (UINT64_C(1) << 63)) return 2;
  return delta < (UINT64_C(1) << 63) ? 1 : -1;
}
