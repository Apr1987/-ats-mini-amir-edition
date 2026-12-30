#ifndef AMIR_BOOT_RECORD_WIRE_H
#define AMIR_BOOT_RECORD_WIRE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AMIR_BOOT_RECORD_WIRE_SIZE 224u
#define AMIR_BOOT_RECORD_WIRE_SCHEMA 2u
#define AMIR_BOOT_PROJECT_ID_CAPACITY 32u
#define AMIR_BOOT_RECORD_WIRE_CRC_OFFSET 220u
#define AMIR_BOOT_RECORD_WIRE_EMPTY_SLOT 0xFFu

typedef enum {
  AMIR_BOOT_PHASE_IDLE = 0,
  AMIR_BOOT_PHASE_REQUESTED = 1,
  AMIR_BOOT_PHASE_RUNNING = 2,
  AMIR_BOOT_PHASE_RETURN_MANAGER = 3
} amir_boot_phase_t;

typedef struct {
  uint64_t sequence;
  uint8_t phase;
  uint8_t launch_slot;
  uint8_t reserved[2];
  char preferred_project_id[AMIR_BOOT_PROJECT_ID_CAPACITY];
  char last_known_good_project_id[AMIR_BOOT_PROJECT_ID_CAPACITY];
  char launch_request_project_id[AMIR_BOOT_PROJECT_ID_CAPACITY];
  char running_project_id[AMIR_BOOT_PROJECT_ID_CAPACITY];
  char fault_project_id[AMIR_BOOT_PROJECT_ID_CAPACITY];
  char unhealthy_project_id[AMIR_BOOT_PROJECT_ID_CAPACITY];
  uint32_t consecutive_fault_count;
} amir_boot_record_wire_t;

typedef enum {
  AMIR_BOOT_WIRE_OK = 0,
  AMIR_BOOT_WIRE_BAD_ARGUMENT,
  AMIR_BOOT_WIRE_BAD_SIZE,
  AMIR_BOOT_WIRE_BAD_MAGIC,
  AMIR_BOOT_WIRE_UNSUPPORTED_SCHEMA,
  AMIR_BOOT_WIRE_BAD_CRC,
  AMIR_BOOT_WIRE_INVALID_FIELD
} amir_boot_wire_status_t;

amir_boot_wire_status_t amir_boot_record_wire_encode(
    const amir_boot_record_wire_t *record,
    uint8_t out[AMIR_BOOT_RECORD_WIRE_SIZE]);

amir_boot_wire_status_t amir_boot_record_wire_decode(
    const uint8_t *bytes, size_t size,
    amir_boot_record_wire_t *out);

uint32_t amir_boot_record_wire_crc32(const uint8_t *data, size_t size);

/* Consume a durable one-shot REQUESTED state into RUNNING. The caller must
 * persist the returned state before changing the boot target. */
amir_boot_wire_status_t amir_boot_record_mark_running(
    amir_boot_record_wire_t *record);

/* Mark a cooperatively returning project. The caller must persist this state
 * before handing control back to the manager. */
amir_boot_wire_status_t amir_boot_record_mark_return_manager(
    amir_boot_record_wire_t *record);

/* Returns 1 when a is newer, -1 when b is newer, 0 when equal,
 * and 2 for the ambiguous half-range distance. */
int amir_boot_sequence_compare(uint64_t a, uint64_t b);

/* Select by sequence when both records are already known valid. The caller
 * supplies logical equality for the equal-sequence case. */

typedef enum {
  AMIR_BOOT_RECORD_CHOICE_FIRST = 0,
  AMIR_BOOT_RECORD_CHOICE_SECOND,
  AMIR_BOOT_RECORD_CHOICE_NONE
} amir_boot_record_choice_t;

/* Select by sequence when both records are already known valid. The caller
 * supplies logical equality for the equal-sequence case. */
amir_boot_record_choice_t amir_boot_record_choose_by_sequence(
    uint64_t first_sequence, uint64_t second_sequence, int records_equal);

/* Select between two already-decoded records. A record is eligible only when
 * its decode status is AMIR_BOOT_WIRE_OK. Equal sequences are accepted only
 * when every logical field matches; half-range ordering is rejected. */
amir_boot_record_choice_t amir_boot_record_wire_choose(
    const amir_boot_record_wire_t *first, amir_boot_wire_status_t first_status,
    const amir_boot_record_wire_t *second, amir_boot_wire_status_t second_status);

#ifdef __cplusplus
}
#endif

#endif
