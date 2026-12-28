#include "esp_log.h"

/*
 * Minimal integration probe for the ESP-IDF 5.5.6 second-stage bootloader.
 *
 * This hook deliberately performs no flash writes and does not alter OTA
 * selection. It proves that the project-specific bootloader component is
 * linked before adding the one-shot launch protocol.
 */
static const char *TAG = "AMIR_BOOT_HOOK";

void bootloader_hooks_include(void) {
  /* Required to pull this static component in despite weak hook symbols. */
}

void bootloader_after_init(void) {
  ESP_LOGI(TAG, "Boot Hub hook linked; stock partition selection remains active");
}
