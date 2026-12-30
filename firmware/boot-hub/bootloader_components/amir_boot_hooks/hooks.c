#include "sdkconfig.h"
#include "esp_log.h"
#include "bootloader_common.h"
#include "bootloader_config.h"
#include "bootloader_utility.h"

void amir_bootloader_try_project_boot(void);

static const char *TAG = "AMIR_BOOT_HOOK";

void bootloader_hooks_include(void) {
  /* Required to pull this static component in despite weak hook symbols. */
}

void bootloader_after_init(void) {
  /* Try the BOOT HUB one-shot request before any diagnostic early-return.
   * If no valid request exists, the stock bootloader selection continues. */
  amir_bootloader_try_project_boot();

  /*
   * Read-only diagnostic probe (the project selector above is separate):
   * - Parse the partition table.
   * - Read both OTA selection records.
   * - Report the stock selection without calling the stock selector, which
   *   may write OTA state when rollback support is enabled.
   *
   * This diagnostic block performs no flash writes or erases. The preceding
   * project selector can commit the RUNNING journal record only when its
   * explicit Direct-execution and RSA signed-app gates are enabled.
   */
  bootloader_state_t state = {0};

  if (!bootloader_utility_load_partition_table(&state)) {
    ESP_LOGE(TAG, "Partition table read/validation failed");
    return;
  }

  ESP_LOGI(TAG,
           "Partition summary: factory=0x%08lx+0x%08lx ota_data=0x%08lx+0x%08lx ota_count=%lu",
           (unsigned long)state.factory.offset,
           (unsigned long)state.factory.size,
           (unsigned long)state.ota_info.offset,
           (unsigned long)state.ota_info.size,
           (unsigned long)state.app_count);

  for (uint32_t i = 0; i < state.app_count && i < MAX_OTA_SLOTS; ++i) {
    ESP_LOGI(TAG, "OTA[%lu]=0x%08lx+0x%08lx",
             (unsigned long)i,
             (unsigned long)state.ota[i].offset,
             (unsigned long)state.ota[i].size);
  }

  if (state.ota_info.offset == 0) {
    ESP_LOGI(TAG, "No otadata partition; stock boot defaults apply");
    return;
  }

  esp_ota_select_entry_t records[2] = {{0}};
  const esp_err_t read_err =
      bootloader_common_read_otadata(&state.ota_info, records);
  if (read_err != ESP_OK) {
    ESP_LOGE(TAG, "otadata read failed: %d", (int)read_err);
    return;
  }

  const bool valid0 = bootloader_common_ota_select_valid(&records[0]);
  const bool valid1 = bootloader_common_ota_select_valid(&records[1]);
  ESP_LOGI(TAG,
           "otadata[0]: seq=%lu state=%lu valid=%u; otadata[1]: seq=%lu state=%lu valid=%u",
           (unsigned long)records[0].ota_seq,
           (unsigned long)records[0].ota_state,
           (unsigned int)valid0,
           (unsigned long)records[1].ota_seq,
           (unsigned long)records[1].ota_state,
           (unsigned int)valid1);

  if (state.app_count == 0) {
    ESP_LOGI(TAG, "No OTA app slots; stock boot defaults apply");
    return;
  }

  const int active = bootloader_common_get_active_otadata(records);
  if (active < 0) {
    if (state.factory.offset != 0) {
      ESP_LOGI(TAG, "No valid active otadata; stock factory fallback applies");
    } else {
      ESP_LOGI(TAG,
               "No valid active otadata and no factory partition; stock bootloader fallback scan applies");
    }
    return;
  }

  const uint32_t raw_sequence = records[active].ota_seq - 1U;
  const uint32_t slot = raw_sequence % state.app_count;
  if (slot >= MAX_OTA_SLOTS || state.ota[slot].offset == 0 ||
      state.ota[slot].size == 0) {
    ESP_LOGE(TAG, "Selected OTA slot %lu has no usable partition entry",
             (unsigned long)slot);
    return;
  }

  ESP_LOGI(TAG,
           "Read-only stock selection: otadata[%d] seq=%lu -> OTA[%lu] at 0x%08lx size=0x%08lx",
           active,
           (unsigned long)records[active].ota_seq,
           (unsigned long)slot,
           (unsigned long)state.ota[slot].offset,
           (unsigned long)state.ota[slot].size);

}
