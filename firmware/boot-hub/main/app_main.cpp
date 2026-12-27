#include "ui_controller.hpp"
#include "board_profile.hpp"

#include <stdint.h>
#include "esp_heap_caps.h"
#include "esp_log.h"

namespace {
constexpr char kTag[] = "AMIR_BOOT_HUB";

void logHeapSnapshot(const char* stage) {
  constexpr uint32_t internalCaps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
  constexpr uint32_t psramCaps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;

  ESP_LOGI(kTag,
           "%s internal: total=%u free=%u largest=%u min_free=%u",
           stage,
           static_cast<unsigned>(heap_caps_get_total_size(internalCaps)),
           static_cast<unsigned>(heap_caps_get_free_size(internalCaps)),
           static_cast<unsigned>(heap_caps_get_largest_free_block(internalCaps)),
           static_cast<unsigned>(heap_caps_get_minimum_free_size(internalCaps)));
  ESP_LOGI(kTag,
           "%s PSRAM: total=%u free=%u largest=%u min_free=%u",
           stage,
           static_cast<unsigned>(heap_caps_get_total_size(psramCaps)),
           static_cast<unsigned>(heap_caps_get_free_size(psramCaps)),
           static_cast<unsigned>(heap_caps_get_largest_free_block(psramCaps)),
           static_cast<unsigned>(heap_caps_get_minimum_free_size(psramCaps)));
}
}  // namespace

extern "C" void app_main(void) {
  logHeapSnapshot("before-ui");
  static amir::boot_hub::UiController ui(
#if defined(AMIR_BOARD_OSPI)
      amir::boot_hub::BoardVariant::Ospi
#else
      amir::boot_hub::BoardVariant::Qspi
#endif
  );
  (void)ui;
  logHeapSnapshot("after-ui");
}
