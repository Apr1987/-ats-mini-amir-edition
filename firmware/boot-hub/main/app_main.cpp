#include "ui_controller.hpp"
#include "ui_runtime.hpp"
#include "esp_idf_encoder_input.hpp"
#include "display_id_reader.hpp"
#include "display_panel.hpp"
#include "board_profile.hpp"

#include <stdint.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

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

const char* pageName(amir::boot_hub::Page page) {
  using amir::boot_hub::Page;
  switch (page) {
    case Page::Home: return "Home";
    case Page::Projects: return "Projects";
    case Page::ProjectDetail: return "ProjectDetail";
    case Page::Catalog: return "Catalog";
    case Page::CatalogDetail: return "CatalogDetail";
    case Page::Storage: return "Storage";
    case Page::Wifi: return "WiFi";
    case Page::BackupRestore: return "BackupRestore";
    case Page::Settings: return "Settings";
    case Page::Recovery: return "Recovery";
    case Page::Confirm: return "Confirm";
  }
  return "Unknown";
}

class SerialUiDisplay final : public amir::boot_hub::IUiDisplay {
 public:
  void present(const amir::boot_hub::UiSnapshot& snapshot) override {
    ESP_LOGI(kTag, "UI page=%s title=%s selected=%u/%u status=%s",
             pageName(snapshot.page), snapshot.title.c_str(),
             static_cast<unsigned>(snapshot.selected + 1U),
             static_cast<unsigned>(snapshot.total_rows),
             snapshot.status.c_str());
    for (std::size_t i = 0; i < snapshot.rows.size(); ++i) {
      const std::size_t absolute = snapshot.first_row + i;
      ESP_LOGI(kTag, "%c %s",
               absolute == snapshot.selected ? '>' : ' ',
               snapshot.rows[i].c_str());
    }
  }
};
}  // namespace

extern "C" void app_main(void) {
  using namespace amir::boot_hub;

  logHeapSnapshot("before-ui");
  const DisplayProbeResult probe = probeDisplayId();
  if (probe.valid()) {
    const DisplayPanelProfile profile = detectDisplayPanel(probe.id);
    ESP_LOGI(kTag, "LCD RDDID=0x%06lX known=%u controller=%s high_gamma=%u",
             static_cast<unsigned long>(probe.id),
             static_cast<unsigned>(profile.known_id),
             profile.controller == DisplayController::Gc9307 ? "GC9307" : "ST7789",
             static_cast<unsigned>(profile.high_gamma));
  } else {
    ESP_LOGW(kTag, "LCD ID probe failed status=%u; staying in serial UI mode",
             static_cast<unsigned>(probe.status));
  }

  static UiController ui(
#if defined(AMIR_BOARD_OSPI)
      BoardVariant::Ospi
#else
      BoardVariant::Qspi
#endif
  );
  static EspIdfEncoderInput encoder(
      static_cast<gpio_num_t>(board::encoder_a),
      static_cast<gpio_num_t>(board::encoder_b),
      static_cast<gpio_num_t>(board::encoder_button));
  static SerialUiDisplay display;

  if (!encoder.initialize()) {
    ESP_LOGE(kTag, "Encoder GPIO initialization failed; no LCD or flash writes attempted.");
    for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
  }

  static UiRuntime runtime(ui, encoder, display);
  logHeapSnapshot("after-encoder-init");
  ESP_LOGI(kTag, "Hardware bring-up mode: LCD ID read-only probe + encoder + serial UI; no LCD init or flash writes.");

  for (;;) {
    runtime.step(5);
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}
