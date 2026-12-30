#include "sdkconfig.h"
#include "esp_log.h"
#include "esp_flash_partitions.h"
#include "esp_image_format.h"
#include "bootloader_common.h"
#include "bootloader_config.h"
#include "bootloader_flash_priv.h"
#include "bootloader_utility.h"
#include "boot_record_wire.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define TAG "AMIR_PROJECT_BOOT"
#define BOOTCTL_SUBTYPE 0x41U
#define PROJECT_POOL_SUBTYPE 0x40U
#define BOOTCTL_BYTES 0x2000U
#define ERASE_BYTES 0x1000U
#define RECORD_BYTES AMIR_BOOT_RECORD_WIRE_SIZE
#define REGISTRY_BANK_BYTES 0x8000U
#define REGISTRY_PREFIX_BYTES 0x10000U
#define REGISTRY_MAGIC 0x42524841U
#define REGISTRY_VERSION 2U
#define REGISTRY_RECORD_COUNT 128U
#define PROJECT_IMAGE_MAX_BYTES (6U * 1024U * 1024U)
#define REGISTRY_RECORD_BYTES 223U
#define REGISTRY_HEADER_BYTES 12U
#define REGISTRY_CRC_OFFSET (REGISTRY_HEADER_BYTES + REGISTRY_RECORD_COUNT * REGISTRY_RECORD_BYTES)
#define REGISTRY_CRC_START 4U
#define REGISTRY_CRC_BYTES (REGISTRY_CRC_OFFSET - REGISTRY_CRC_START)

#if defined(CONFIG_AMIR_BOOT_HUB_DIRECT_EXECUTION) && CONFIG_AMIR_BOOT_HUB_DIRECT_EXECUTION

typedef struct __attribute__((packed)) {
  char id[48];
  char name[64];
  char version[32];
  char sha256[65];
  uint32_t image_size;
  uint32_t offset;
  uint32_t length;
  uint8_t state;
  uint8_t flags;
} project_record_t;

typedef struct __attribute__((packed)) {
  uint32_t magic;
  uint16_t version;
  uint16_t count;
  uint32_t sequence;
} registry_header_t;

typedef struct {
  uint32_t offset;
  uint32_t size;
} flash_region_t;

typedef struct {
  uint32_t sequence;
  uint32_t crc;
  uint16_t count;
  uint8_t valid;
} registry_bank_info_t;

_Static_assert(sizeof(project_record_t) == REGISTRY_RECORD_BYTES,
               "Bootloader registry record layout drifted from the app registry.");
_Static_assert(sizeof(registry_header_t) == REGISTRY_HEADER_BYTES,
               "Bootloader registry header layout mismatch.");
_Static_assert((REGISTRY_CRC_BYTES & 3U) == 0U,
               "Registry CRC scan must remain flash-read aligned.");
_Static_assert((RECORD_BYTES & 3U) == 0U,
               "Boot journal records must remain flash-write aligned.");
_Static_assert(REGISTRY_CRC_OFFSET + sizeof(uint32_t) <= REGISTRY_BANK_BYTES,
               "Registry CRC exceeds its reserved bank.");

static uint8_t io_chunk[256] __attribute__((aligned(4)));
static uint32_t record_words[57] __attribute__((aligned(4)));
static uint32_t journal_words[RECORD_BYTES / sizeof(uint32_t)] __attribute__((aligned(4)));
/* Keep large boot-time workspaces out of the constrained bootloader stack. */
static esp_partition_info_t partition_table[ESP_PARTITION_TABLE_MAX_ENTRIES]
    __attribute__((aligned(4)));
static amir_boot_record_wire_t journal_records[2];
static amir_boot_record_wire_t journal_request;
static amir_boot_record_wire_t journal_running;
static esp_image_metadata_t image_metadata;
static uint8_t verified_image_digest[32];
static uint8_t expected_image_digest[32];

static uint32_t crc32_update(uint32_t crc, const uint8_t *data, size_t size) {
  for (size_t i = 0; i < size; ++i) {
    crc ^= data[i];
    for (unsigned bit = 0; bit < 8; ++bit) {
      crc = (crc >> 1U) ^ (0xEDB88320U & (0U - (crc & 1U)));
    }
  }
  return crc;
}

static int read_flash(uint32_t offset, void *output, size_t size) {
  /* BOOT HUB's bootctl and project_pool partitions are deliberately plain data
   * partitions (no encrypted flag in the candidate table). Match app-side
   * esp_partition_read semantics instead of decrypting them unconditionally. */
  return bootloader_flash_read(offset, output, size, false) == ESP_OK;
}

static int find_data_partition(const esp_partition_info_t *table, int count,
                               const char *label, uint8_t subtype,
                               uint32_t required_size, flash_region_t *out) {
  int found = 0;
  for (int i = 0; i < count; ++i) {
    const esp_partition_info_t *entry = &table[i];
    if (entry->magic != ESP_PARTITION_MAGIC || entry->type != PART_TYPE_DATA ||
        entry->subtype != subtype || memcmp(entry->label, label, strlen(label)) != 0 ||
        entry->label[strlen(label)] != 0 || entry->pos.offset == 0 ||
        (entry->pos.offset & (ERASE_BYTES - 1U)) != 0 ||
        (entry->pos.size & (ERASE_BYTES - 1U)) != 0 ||
        (required_size != 0U && entry->pos.size != required_size)) {
      continue;
    }
    if (found) return 0;
    out->offset = entry->pos.offset;
    out->size = entry->pos.size;
    found = 1;
  }
  return found;
}

static int registry_bank_info(uint32_t base, uint32_t bank,
                              registry_bank_info_t *info) {
  registry_header_t header;
  uint32_t stored_crc = 0;
  if (!read_flash(base + bank * REGISTRY_BANK_BYTES, &header, sizeof(header)) ||
      header.magic != REGISTRY_MAGIC || header.version != REGISTRY_VERSION ||
      header.count > REGISTRY_RECORD_COUNT) {
    return 0;
  }

  uint32_t crc = 0xFFFFFFFFU;
  uint32_t cursor = REGISTRY_CRC_START;
  uint32_t remaining = REGISTRY_CRC_BYTES;
  while (remaining != 0U) {
    const size_t count = remaining > sizeof(io_chunk) ? sizeof(io_chunk) : remaining;
    if (!read_flash(base + bank * REGISTRY_BANK_BYTES + cursor, io_chunk, count)) {
      return 0;
    }
    crc = crc32_update(crc, io_chunk, count);
    cursor += (uint32_t)count;
    remaining -= (uint32_t)count;
  }
  crc = ~crc;
  if (!read_flash(base + bank * REGISTRY_BANK_BYTES + REGISTRY_CRC_OFFSET,
                  &stored_crc, sizeof(stored_crc)) || stored_crc != crc) {
    return 0;
  }

  info->sequence = header.sequence;
  info->crc = stored_crc;
  info->count = header.count;
  info->valid = 1U;
  return 1;
}

static int registry_select_bank(uint32_t base, uint32_t *selected,
                                registry_bank_info_t *selected_info) {
  registry_bank_info_t first = {0}, second = {0};
  const int valid_first = registry_bank_info(base, 0U, &first);
  const int valid_second = registry_bank_info(base, 1U, &second);
  if (!valid_first && !valid_second) return 0;
  if (valid_first && !valid_second) {
    *selected = 0U; *selected_info = first; return 1;
  }
  if (!valid_first && valid_second) {
    *selected = 1U; *selected_info = second; return 1;
  }
  if (first.sequence == second.sequence) {
    if (first.crc != second.crc) return 0;
    *selected = 0U; *selected_info = first; return 1;
  }
  /* Serial-number arithmetic has no ordering at exactly half the uint32
   * range. Treat that state as registry corruption, never pick a bank. */
  if ((uint32_t)(second.sequence - first.sequence) == 0x80000000U) return 0;
  if ((uint32_t)(second.sequence - first.sequence) < 0x80000000U) {
    *selected = 1U; *selected_info = second;
  } else {
    *selected = 0U; *selected_info = first;
  }
  return 1;
}

static int valid_hex_digest(const char digest[65]) {
  if (digest[64] != 0) return 0;
  for (unsigned i = 0; i < 64U; ++i) {
    const char c = digest[i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
          (c >= 'A' && c <= 'F'))) return 0;
  }
  return 1;
}

static int hex_nibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static int verify_project_digest(const flash_region_t *image,
                                 const char expected_hex[65]) {
  // ESP32-S3 bootloader SHA hardware consumes complete 32-bit words.
  // ESP-IDF application images are word-aligned; reject malformed extents
  // before calling the ROM-backed helper rather than triggering its assert.
  if (image == NULL || (image->offset & 3U) != 0U ||
      (image->size & 3U) != 0U || !valid_hex_digest(expected_hex)) return 0;
  for (unsigned i = 0; i < 32U; ++i) {
    const int high = hex_nibble(expected_hex[i * 2U]);
    const int low = hex_nibble(expected_hex[i * 2U + 1U]);
    if (high < 0 || low < 0) return 0;
    expected_image_digest[i] = (uint8_t)((high << 4) | low);
  }
  if (bootloader_common_get_sha256_of_partition(
          image->offset, image->size, PART_TYPE_DATA,
          verified_image_digest) != ESP_OK) {
    return 0;
  }
  return memcmp(verified_image_digest, expected_image_digest,
                sizeof(verified_image_digest)) == 0;
}

static int find_project_image(const flash_region_t *pool,
                              const registry_bank_info_t *bank,
                              uint32_t bank_index, const char *project_id,
                              flash_region_t *image,
                              char expected_sha256[65]) {
  if (pool->size <= REGISTRY_PREFIX_BYTES || project_id == NULL ||
      project_id[0] == 0) return 0;

  for (uint16_t i = 0; i < bank->count; ++i) {
    const uint32_t record_offset = pool->offset + bank_index * REGISTRY_BANK_BYTES +
        REGISTRY_HEADER_BYTES + (uint32_t)i * REGISTRY_RECORD_BYTES;
    const uint32_t aligned_offset = record_offset & ~3U;
    const uint32_t delta = record_offset - aligned_offset;
    const uint32_t read_size = (delta + REGISTRY_RECORD_BYTES + 3U) & ~3U;
    if (read_size > sizeof(record_words) ||
        !read_flash(aligned_offset, record_words, read_size)) return 0;

    project_record_t record;
    memcpy(&record, (const uint8_t *)record_words + delta, sizeof(record));
    if (record.id[0] == 0 || memchr(record.id, 0, sizeof(record.id)) == NULL)
      return 0;
    const size_t id_length = strlen(record.id);
    if (id_length < 2U || id_length > 31U || record.id[id_length - 1U] == '-') return 0;
    for (size_t id_index = 0; id_index < id_length; ++id_index) {
      const char id_char = record.id[id_index];
      const int alpha = id_char >= 'a' && id_char <= 'z';
      const int digit = id_char >= '0' && id_char <= '9';
      if (!(alpha || digit || (id_char == '-' && id_index != 0U))) return 0;
    }
    if (strcmp(record.id, project_id) != 0) continue;

    const uint8_t board_mask =
#if defined(CONFIG_AMIR_BOARD_OSPI) && CONFIG_AMIR_BOARD_OSPI
        0x01U;
#elif defined(CONFIG_AMIR_BOARD_QSPI) && CONFIG_AMIR_BOARD_QSPI
        0x02U;
#else
        0U;
#endif
    const uint8_t compatible = (uint8_t)((record.flags >> 1U) & 0x07U);
    if (record.state != 1U || (record.flags & 0x10U) == 0U ||
        (record.flags & ~0x1FU) != 0U || board_mask == 0U ||
        (compatible & board_mask) == 0U || !valid_hex_digest(record.sha256) ||
        record.image_size < 4U || record.image_size > PROJECT_IMAGE_MAX_BYTES ||
        (record.image_size & 3U) != 0U ||
        record.length == 0U ||
        record.image_size > record.length ||
        record.offset < REGISTRY_PREFIX_BYTES ||
        (record.offset & (ERASE_BYTES - 1U)) != 0U ||
        (record.length & (ERASE_BYTES - 1U)) != 0U ||
        (uint64_t)record.offset + record.length > pool->size) {
      return 0;
    }
    image->offset = pool->offset + record.offset;
    image->size = record.image_size;
    memcpy(expected_sha256, record.sha256, sizeof(record.sha256));
    return 1;
  }
  return 0;
}

static int read_active_journal(const flash_region_t *journal,
                               amir_boot_record_wire_t *record,
                               uint8_t *active_slot) {
  amir_boot_wire_status_t status[2];
  for (uint8_t slot = 0; slot < 2U; ++slot) {
    if (!read_flash(journal->offset + (uint32_t)slot * ERASE_BYTES,
                    journal_words, RECORD_BYTES)) return 0;
    status[slot] = amir_boot_record_wire_decode(
        (const uint8_t *)journal_words, RECORD_BYTES, &journal_records[slot]);
  }
  const amir_boot_record_choice_t choice = amir_boot_record_wire_choose(
      &journal_records[0], status[0], &journal_records[1], status[1]);
  if (choice == AMIR_BOOT_RECORD_CHOICE_NONE) return 0;
  *active_slot = (choice == AMIR_BOOT_RECORD_CHOICE_FIRST) ? 0U : 1U;
  *record = journal_records[*active_slot];
  return 1;
}

static int persist_running_record(const flash_region_t *journal,
                                  const amir_boot_record_wire_t *current,
                                  uint8_t active_slot,
                                  amir_boot_record_wire_t *running) {
  *running = *current;
  if (amir_boot_record_mark_running(running) != AMIR_BOOT_WIRE_OK) return 0;
  // The shared journal uses modular uint64 serial arithmetic; rollover is valid.
  running->sequence = current->sequence + 1U;
  uint8_t *encoded = (uint8_t *)journal_words;
  if (amir_boot_record_wire_encode(running, encoded) != AMIR_BOOT_WIRE_OK)
    return 0;

  const uint8_t target = (uint8_t)(1U - active_slot);
  const uint32_t target_offset = journal->offset + (uint32_t)target * ERASE_BYTES;
  if (bootloader_flash_erase_range(target_offset, ERASE_BYTES) != ESP_OK ||
      bootloader_flash_write(target_offset, encoded, RECORD_BYTES, false) != ESP_OK) {
    (void)bootloader_flash_erase_range(target_offset, ERASE_BYTES);
    return 0;
  }

  uint8_t *readback = (uint8_t *)record_words;
  if (!read_flash(target_offset, readback, RECORD_BYTES) ||
      memcmp(encoded, readback, RECORD_BYTES) != 0) {
    (void)bootloader_flash_erase_range(target_offset, ERASE_BYTES);
    return 0;
  }
  amir_boot_record_wire_t check;
  if (amir_boot_record_wire_decode(readback, RECORD_BYTES, &check) != AMIR_BOOT_WIRE_OK ||
      check.sequence != running->sequence || check.phase != AMIR_BOOT_PHASE_RUNNING ||
      strcmp(check.running_project_id, running->running_project_id) != 0) {
    (void)bootloader_flash_erase_range(target_offset, ERASE_BYTES);
    return 0;
  }
  return 1;
}

static int direct_signing_configured(void) {
#if defined(CONFIG_SECURE_SIGNED_APPS_NO_SECURE_BOOT) && \
    CONFIG_SECURE_SIGNED_APPS_NO_SECURE_BOOT && \
    defined(CONFIG_SECURE_SIGNED_APPS_RSA_SCHEME) && \
    CONFIG_SECURE_SIGNED_APPS_RSA_SCHEME && \
    defined(CONFIG_SECURE_SIGNED_ON_BOOT_NO_SECURE_BOOT) && \
    CONFIG_SECURE_SIGNED_ON_BOOT_NO_SECURE_BOOT && \
    defined(CONFIG_SECURE_SIGNED_ON_UPDATE_NO_SECURE_BOOT) && \
    CONFIG_SECURE_SIGNED_ON_UPDATE_NO_SECURE_BOOT
  return 1;
#else
  return 0;
#endif
}

#endif /* CONFIG_AMIR_BOOT_HUB_DIRECT_EXECUTION */

void amir_bootloader_try_project_boot(void) {
#if !defined(CONFIG_AMIR_BOOT_HUB_DIRECT_EXECUTION) || !CONFIG_AMIR_BOOT_HUB_DIRECT_EXECUTION
  ESP_LOGW(TAG, "Direct project execution disabled by the default Kconfig gate.");
  return;
#else
  /* Keep the Direct code path build-testable without a production key. This
   * runtime gate is checked before any partition read or flash write. */
  if (!direct_signing_configured()) {
    ESP_LOGW(TAG, "Direct project execution disabled: RSA signed-app validation, boot and update gates are required.");
    return;
  }
  int partition_count = 0;
  bootloader_state_t state = {0};
  flash_region_t journal = {0}, pool = {0};
  uint8_t active_slot = 0U;
  uint32_t bank_index = 0U;
  registry_bank_info_t bank = {0};
  flash_region_t image = {0};
  char expected_sha256[65] = {0};
  esp_partition_pos_t image_position = {0};
  memset(&image_metadata, 0, sizeof(image_metadata));

  if (!bootloader_utility_load_partition_table(&state)) return;
  if (!read_flash(ESP_PARTITION_TABLE_OFFSET, partition_table, ESP_PARTITION_TABLE_MAX_LEN) ||
      esp_partition_table_verify(partition_table, false, &partition_count) != ESP_OK) return;
  if (!find_data_partition(partition_table, partition_count, "bootctl", BOOTCTL_SUBTYPE,
                           BOOTCTL_BYTES, &journal) ||
      !find_data_partition(partition_table, partition_count, "project_pool",
                           PROJECT_POOL_SUBTYPE, 0U, &pool) ||
      pool.size <= REGISTRY_PREFIX_BYTES) return;

  if (read_active_journal(&journal, &journal_request, &active_slot) &&
      journal_request.phase == AMIR_BOOT_PHASE_REQUESTED &&
      journal_request.launch_slot == 0U && journal_request.launch_request_project_id[0] != 0) {
    if (registry_select_bank(pool.offset, &bank_index, &bank) &&
        find_project_image(&pool, &bank, bank_index,
                           journal_request.launch_request_project_id, &image,
                           expected_sha256)) {
      image_position.offset = image.offset;
      image_position.size = image.size;
      image_metadata.start_addr = image.offset;
      if (esp_image_verify(ESP_IMAGE_VERIFY_SILENT,
                           &image_position, &image_metadata) == ESP_OK &&
          image_metadata.image_len == image.size &&
          verify_project_digest(&image, expected_sha256) &&
          persist_running_record(&journal, &journal_request, active_slot, &journal_running)) {
        ESP_LOGI(TAG, "Launching verified project '%s' from project_pool offset 0x%08lx.",
                 journal_running.running_project_id, (unsigned long)image.offset);
        state.test.offset = image.offset;
        state.test.size = image.size;
        bootloader_utility_load_boot_image(&state, TEST_APP_INDEX);
      }
    }
    ESP_LOGW(TAG, "Project request was not bootable; returning to BOOT HUB manager.");
  }

  /* Delegate manager selection to ESP-IDF so NEW/PENDING_VERIFY OTA states
   * are handled correctly. The candidate layout puts BOOT HUB in factory;
   * OTA0 is the rollback/update slot. */
  int manager_index = bootloader_utility_get_selected_boot_partition(&state);
  if (manager_index < FACTORY_INDEX) manager_index = FACTORY_INDEX;
  ESP_LOGI(TAG, "No consumable project request; loading manager partition index %d.",
           manager_index);
  bootloader_utility_load_boot_image(&state, manager_index);
#endif  /* Direct compile gate */
}
