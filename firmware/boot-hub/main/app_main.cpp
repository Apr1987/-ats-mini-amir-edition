#include "Display.h"
#include "ui_controller.hpp"
#include "ui_runtime.hpp"
#include "rendered_ui_display.hpp"
#include "lovyan_gfx_ui_canvas.hpp"
#include "esp_idf_encoder_input.hpp"
#include "esp_idf_wifi_driver.hpp"
#include "wifi_ui_controller.hpp"
#include "board_profile.hpp"
#include "boot_control_service.hpp"
#include "boot_control_project_execution.hpp"
#include "boot_execution_gate.hpp"
#include "registry_project_availability.hpp"
#include "boot_control_store.hpp"
#include "esp_partition_boot_record_storage.hpp"
#include "esp_partition_project_registry.hpp"
#include "esp_partition_project_image_store.hpp"
#include "project_manager.hpp"
#include "catalog_repository.hpp"
#include "catalog_refresh_coordinator.hpp"
#include "esp_idf_catalog_sequence_store.hpp"
#include "catalog_refresh_source_adapter.hpp"
#include "catalog_project_provider.hpp"
#include "esp_idf_catalog_document_transport.hpp"
#include "esp_idf_catalog_document_decoder.hpp"
#include "sdkconfig.h"
#include "project_manager_ui_command_handler.hpp"
#include "repository_project_installer.hpp"
#include "esp_idf_project_command_worker.hpp"
#include "esp_idf_package_image_verifier.hpp"
#include "esp_idf_https_package_source.hpp"
#include "usb_backup_service.hpp"
#include "power_control.hpp"
#include "esp_sleep.h"
#include "driver/rtc_io.h"
#include "esp_partition.h"
#include "esp_flash.h"
#include "esp_system.h"
#include "esp_ota_ops.h"

#include <stdint.h>
#include <utility>
#include <vector>

extern "C" {
extern const std::uint8_t catalog_seed_json_start[] asm("_binary_catalog_seed_json_start");
extern const std::uint8_t catalog_seed_json_end[] asm("_binary_catalog_seed_json_end");
}
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {
constexpr char kTag[] = "AMIR_BOOT_HUB";

void releaseDeepSleepPowerHolds();
bool restorePowerOutputs(gpio_num_t radio_power, gpio_num_t audio_mute,
                         gpio_num_t audio_amp, gpio_num_t backlight);

class EspIdfPowerControl final : public amir::boot_hub::IPowerControl {
 public:
  bool execute(amir::boot_hub::PowerAction action) override {
    using amir::boot_hub::PowerAction;
    if (action == PowerAction::LowPowerShutdown) {
      const gpio_num_t rtc_wake_pin =
          static_cast<gpio_num_t>(amir::boot_hub::board::encoder_button);
      // GPIO21 is an RTC-capable pin on ESP32-S3. Configure its RTC-domain
      // pull-up explicitly; a digital GPIO pull-up is not a reliable deep-sleep
      // wake bias when the RTC peripheral domain is powered down.
      if (rtc_gpio_init(rtc_wake_pin) != ESP_OK ||
          rtc_gpio_set_direction(rtc_wake_pin, RTC_GPIO_MODE_INPUT_ONLY) != ESP_OK ||
          rtc_gpio_pullup_en(rtc_wake_pin) != ESP_OK ||
          rtc_gpio_pulldown_dis(rtc_wake_pin) != ESP_OK ||
          esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON) != ESP_OK ||
          esp_sleep_enable_ext1_wakeup(1ULL << amir::boot_hub::board::encoder_button,
                                       ESP_EXT1_WAKEUP_ANY_LOW) != ESP_OK) {
        ESP_LOGE(kTag, "Low-power shutdown refused: RTC encoder wake source setup failed.");
        return false;
      }
      // Put every documented high-current receiver/audio block into its
      // inactive state before sleeping. These GPIOs are active-high on ATS Mini.
      const gpio_num_t radio_power =
          static_cast<gpio_num_t>(amir::boot_hub::board::radio_power_enable);
      const gpio_num_t audio_mute =
          static_cast<gpio_num_t>(amir::boot_hub::board::audio_mute);
      const gpio_num_t audio_amp =
          static_cast<gpio_num_t>(amir::boot_hub::board::audio_amp_enable);
      const gpio_num_t backlight =
          static_cast<gpio_num_t>(amir::boot_hub::board::lcd_backlight);
      if (gpio_set_direction(radio_power, GPIO_MODE_OUTPUT) != ESP_OK ||
          gpio_set_direction(audio_mute, GPIO_MODE_OUTPUT) != ESP_OK ||
          gpio_set_direction(audio_amp, GPIO_MODE_OUTPUT) != ESP_OK ||
          gpio_set_direction(backlight, GPIO_MODE_OUTPUT) != ESP_OK ||
          gpio_set_level(audio_mute, 1) != ESP_OK ||
          gpio_set_level(audio_amp, 0) != ESP_OK ||
          gpio_set_level(radio_power, 0) != ESP_OK ||
          gpio_set_level(backlight, 0) != ESP_OK) {
        // A failure can occur after earlier pins have already changed. Restore
        // the complete active state instead of leaving the receiver partially
        // powered down while returning to the UI.
        if (!restorePowerOutputs(radio_power, audio_mute, audio_amp, backlight))
          ESP_LOGE(kTag, "GPIO setup failed and one or more power outputs could not be restored.");
        ESP_LOGE(kTag, "Low-power shutdown refused: peripheral power-down GPIO setup failed.");
        return false;
      }
      // ESP32-S3 digital pads need per-pad and global hold to retain their
      // output levels through deep sleep.
      if (gpio_hold_en(audio_mute) != ESP_OK ||
          gpio_hold_en(audio_amp) != ESP_OK ||
          gpio_hold_en(radio_power) != ESP_OK ||
          gpio_hold_en(backlight) != ESP_OK) {
        if (!restorePowerOutputs(radio_power, audio_mute, audio_amp, backlight))
          ESP_LOGE(kTag, "GPIO hold setup failed and one or more outputs could not be restored.");
        ESP_LOGE(kTag, "Low-power shutdown refused: GPIO pad hold setup failed.");
        return false;
      }
      gpio_deep_sleep_hold_en();
      ESP_LOGW(kTag, "Receiver LDO, audio amplifier and LCD backlight disabled; entering deep sleep (not physical power-off).");
      esp_deep_sleep_start();
      // Defensive cleanup if the sleep API unexpectedly returns.
      if (!restorePowerOutputs(radio_power, audio_mute, audio_amp, backlight))
        ESP_LOGE(kTag, "Unexpected deep-sleep return; one or more power outputs could not be restored.");
      return false;
    }
    if (action == PowerAction::EmergencyRestart)
      ESP_LOGW(kTag, "Emergency software restart requested.");
    else
      ESP_LOGI(kTag, "Software restart requested.");
    esp_restart();
    return true;
  }

  bool configureAutoShutdown(std::uint32_t seconds) override {
    const bool configured = idle_timer_.configure(seconds);
    if (configured)
      ESP_LOGI(kTag, "Automatic low-power shutdown %s.",
               seconds == 0 ? "disabled" : "configured");
    return configured;
  }

  void notifyActivity() override { idle_timer_.notifyActivity(); }

  void tick(std::uint32_t elapsed_ms) override {
    if (idle_timer_.tick(elapsed_ms)) {
      ESP_LOGW(kTag, "Idle timeout reached; starting low-power shutdown.");
      execute(amir::boot_hub::PowerAction::LowPowerShutdown);
    }
  }

 private:
  amir::boot_hub::PowerIdleTimer idle_timer_;
};

void releaseDeepSleepPowerHolds() {
  gpio_deep_sleep_hold_dis();
  const gpio_num_t pins[] = {
      static_cast<gpio_num_t>(amir::boot_hub::board::audio_mute),
      static_cast<gpio_num_t>(amir::boot_hub::board::audio_amp_enable),
      static_cast<gpio_num_t>(amir::boot_hub::board::radio_power_enable),
      static_cast<gpio_num_t>(amir::boot_hub::board::lcd_backlight)};
  for (const gpio_num_t pin : pins) {
    (void)gpio_hold_dis(pin);
  }
}

bool restorePowerOutputs(gpio_num_t radio_power, gpio_num_t audio_mute,
                         gpio_num_t audio_amp, gpio_num_t backlight) {
  releaseDeepSleepPowerHolds();
  bool restored = true;
  const auto set_output = [&restored](gpio_num_t pin, int level) {
    if (gpio_set_direction(pin, GPIO_MODE_OUTPUT) != ESP_OK) {
      restored = false;
      return;
    }
    if (gpio_set_level(pin, level) != ESP_OK) restored = false;
  };

  // Keep the audio muted while restoring the receiver supply and display.
  set_output(audio_mute, 1);
  set_output(radio_power, 1);
  set_output(backlight, 1);
  vTaskDelay(pdMS_TO_TICKS(30));
  set_output(audio_amp, 1);
  set_output(audio_mute, 0);
  return restored;
}

void logFlashIdentity() {
  std::uint32_t flash_id = 0;
  std::uint32_t flash_size_bytes = 0;
  const esp_err_t id_status = esp_flash_read_id(esp_flash_default_chip, &flash_id);
  const esp_err_t size_status = esp_flash_get_size(esp_flash_default_chip, &flash_size_bytes);
  if (id_status == ESP_OK && size_status == ESP_OK) {
    ESP_LOGI(kTag,
             "Read-only flash identity: JEDEC=0x%06lX capacity=%lu bytes (%lu MiB)",
             static_cast<unsigned long>(flash_id),
             static_cast<unsigned long>(flash_size_bytes),
             static_cast<unsigned long>(flash_size_bytes / (1024U * 1024U)));
    if (flash_size_bytes != 16U * 1024U * 1024U) {
      ESP_LOGW(kTag,
               "Detected flash capacity differs from the 16 MiB design assumption; deployment remains blocked.");
    }
  } else {
    ESP_LOGW(kTag,
             "Read-only flash identity unavailable: read_id=%d get_size=%d; deployment remains blocked.",
             static_cast<int>(id_status), static_cast<int>(size_status));
  }
}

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

std::uint32_t catalogRetryDelaySeconds(std::uint8_t attempts) {
  std::uint32_t seconds = 30U;
  for (std::uint8_t i = 1U; i < attempts && seconds < 900U; ++i) {
    seconds = seconds > 450U ? 900U : seconds * 2U;
  }
  return seconds;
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
    case Page::Power: return "Power";
    case Page::PowerConfirm: return "PowerConfirm";
    case Page::Confirm: return "Confirm";
  }
  return "Unknown";
}

class SessionOnlyCredentialStore final : public amir::boot_hub::IWifiCredentialStore {
 public:
  bool save(const std::string&, const std::string&) override { return false; }
  bool load(const std::string&, std::string&) const override { return false; }
  bool erase(const std::string&) override { return false; }
};


constexpr bool directSelectorEnabled() {
#if defined(CONFIG_AMIR_BOOT_HUB_DIRECT_EXECUTION) && CONFIG_AMIR_BOOT_HUB_DIRECT_EXECUTION
  return true;
#else
  return false;
#endif
}

constexpr bool rsaSignedAppsEnabled() {
#if defined(CONFIG_SECURE_SIGNED_APPS_NO_SECURE_BOOT) && CONFIG_SECURE_SIGNED_APPS_NO_SECURE_BOOT && \
    defined(CONFIG_SECURE_SIGNED_APPS_RSA_SCHEME) && CONFIG_SECURE_SIGNED_APPS_RSA_SCHEME
  return true;
#else
  return false;
#endif
}

constexpr bool signedAppBootValidationEnabled() {
#if defined(CONFIG_SECURE_SIGNED_ON_BOOT_NO_SECURE_BOOT) && CONFIG_SECURE_SIGNED_ON_BOOT_NO_SECURE_BOOT
  return true;
#else
  return false;
#endif
}

constexpr bool signedAppUpdateValidationEnabled() {
#if defined(CONFIG_SECURE_SIGNED_ON_UPDATE_NO_SECURE_BOOT) && CONFIG_SECURE_SIGNED_ON_UPDATE_NO_SECURE_BOOT
  return true;
#else
  return false;
#endif
}

void confirmPendingManagerImage() {
#if defined(CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE) && CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
  const esp_partition_t* running = esp_ota_get_running_partition();
  esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
  if (running != nullptr &&
      esp_ota_get_state_partition(running, &state) == ESP_OK &&
      state == ESP_OTA_IMG_PENDING_VERIFY) {
    const esp_err_t status = esp_ota_mark_app_valid_cancel_rollback();
    if (status != ESP_OK) {
      ESP_LOGE(kTag, "Manager OTA self-validation failed (%d); restarting for rollback.",
               static_cast<int>(status));
      esp_restart();
    }
    ESP_LOGI(kTag, "Manager OTA image validated; rollback protection committed.");
  }
#endif
}

amir::boot_hub::BootResetReason mapBootResetReason(esp_reset_reason_t reason) {
  using amir::boot_hub::BootResetReason;
  switch (reason) {
    case ESP_RST_POWERON: return BootResetReason::PowerOn;
    case ESP_RST_EXT: return BootResetReason::External;
    case ESP_RST_SW: return BootResetReason::Software;
    case ESP_RST_PANIC:
    case ESP_RST_CPU_LOCKUP: return BootResetReason::Panic;
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return BootResetReason::Watchdog;
    default: return BootResetReason::Unknown;
  }
}

class UnavailableProjectBackup final : public amir::boot_hub::IProjectBackup {
 public:
  amir::boot_hub::OperationResult create(std::string_view) override {
    return {amir::boot_hub::OperationCode::BackupUnavailable,
            "Use the host USB client for project-image backup; full-flash backup is not available."};
  }
  amir::boot_hub::OperationResult restore(std::string_view) override {
    return {amir::boot_hub::OperationCode::RestoreUnavailable,
            "Use the host USB client for signed-catalog project restore; this is not full-flash recovery."};
  }
};

class SerialUiDisplay final : public amir::boot_hub::IUiDisplay {
 public:
  void present(const amir::boot_hub::UiSnapshot& snapshot) override {
    ESP_LOGI(kTag, "UI page=%s title=%s selected=%u/%u status=%s",
             pageName(snapshot.page), snapshot.title.c_str(),
             static_cast<unsigned>(snapshot.selected + 1U),
             static_cast<unsigned>(snapshot.total_rows),
             snapshot.status.data());
    for (std::size_t i = 0; i < snapshot.rows.size(); ++i) {
      const std::size_t absolute = snapshot.first_row + i;
      ESP_LOGI(kTag, "%c %s",
               absolute == snapshot.selected ? '>' : ' ',
               snapshot.rows[i].c_str());
    }
  }
  void presentWifi(const amir::boot_hub::WifiUiSnapshot& snapshot) override {
    ESP_LOGI(kTag, "Wi-Fi page=%u status=%s ip=%s",
             static_cast<unsigned>(snapshot.page), snapshot.status.data(),
             snapshot.ip_address.data());
  }
};
}  // namespace

extern "C" void app_main(void) {
  using namespace amir::boot_hub;

  // Release any GPIO latches left by deep sleep before peripheral bring-up.
  releaseDeepSleepPowerHolds();
  logFlashIdentity();
  logHeapSnapshot("before-display-init");

  // Reuse the exact ATS Mini panel/bus implementation. It performs RDDID
  // through its LovyanGFX bus handoff and selects ST7789 or GC9307 itself.
  static LGFX lcd;
  const bool display_ready = lcd.init();
  if (display_ready) {
    lcd.setRotation(3);  // Same landscape orientation used by ATS Mini.
    lcd.fillScreen(0x0841);

    if (gpio_set_direction(static_cast<gpio_num_t>(board::lcd_backlight),
                           GPIO_MODE_OUTPUT) == ESP_OK &&
        gpio_set_level(static_cast<gpio_num_t>(board::lcd_backlight), 1) == ESP_OK) {
      ESP_LOGI(kTag, "LCD ready: RDDID=0x%06lX, %ux%u",
               static_cast<unsigned long>(lcd.getDisplayId()),
               static_cast<unsigned>(lcd.width()),
               static_cast<unsigned>(lcd.height()));
    } else {
      ESP_LOGW(kTag, "LCD initialized, but backlight GPIO setup failed.");
    }
  } else {
    ESP_LOGW(kTag, "LovyanGFX LCD initialization failed; using serial UI fallback.");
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
  static LovyanGfxUiCanvas canvas(lcd);
  static RenderedUiDisplay lcd_display(canvas);
  static SerialUiDisplay serial_display;
  // ESP-IDF event callbacks retain this object, so it must have static lifetime.
  static EspIdfWifiDriver wifi_driver;
  static SessionOnlyCredentialStore session_store;
  static WifiService wifi_service(wifi_driver, session_store);
  static WifiUiController wifi_ui;

#if defined(AMIR_BOARD_OSPI)
  constexpr std::uint8_t catalog_board_mask = CatalogBoardOspi;
#else
  constexpr std::uint8_t catalog_board_mask = CatalogBoardQspi;
#endif
  static CatalogRepository catalog_repository;
  static EspIdfCatalogDocumentTransport catalog_transport;
  static EspIdfCatalogDocumentDecoder catalog_decoder(catalog_board_mask);

  // Seed the UI with the repository's canonical catalog while offline. This
  // bundled copy is informational only: the source catalog currently marks
  // every entry info-only/USB-only, and no unsigned entry can become installable.
  // A verified online signature refresh atomically replaces this snapshot.
  {
    const std::vector<std::uint8_t> bundled_document(
        catalog_seed_json_start, catalog_seed_json_end - 1U);
    std::vector<CatalogProjectEntry> bundled_entries;
    std::uint64_t bundled_catalog_sequence = 0;
    if (catalog_decoder.decode(bundled_document, bundled_entries,
                               bundled_catalog_sequence) &&
        catalog_repository.replaceDocument(std::move(bundled_entries))) {
      ESP_LOGI(kTag, "Bundled offline catalog loaded: entries=%u (metadata only).",
               static_cast<unsigned>(catalog_repository.size()));
    } else {
      ESP_LOGW(kTag, "Bundled offline catalog rejected; online refresh remains independent.");
    }
  }
  static MbedTlsCatalogSignatureVerifier catalog_verifier(
      CONFIG_AMIR_BOOT_HUB_CATALOG_PUBLIC_KEY_PEM);
  static EspIdfCatalogSequenceStore catalog_sequence_store;
  if (!catalog_sequence_store.initialize())
    ESP_LOGW(kTag, "Catalog anti-rollback NVS unavailable; online refresh fails closed.");
  else
    ESP_LOGI(kTag, "Catalog anti-rollback namespace initialized.");
  static CatalogRefreshCoordinator catalog_coordinator(
      catalog_repository, catalog_transport, catalog_verifier, catalog_decoder,
      catalog_sequence_store);
  static CatalogRefreshSourceAdapter catalog_refresh_source(
      catalog_coordinator, CONFIG_AMIR_BOOT_HUB_CATALOG_URL);
  if (!encoder.initialize()) {
    ESP_LOGE(kTag, "Encoder GPIO initialization failed; no flash writes attempted.");
    for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
  }

  IUiDisplay& active_display = display_ready
      ? static_cast<IUiDisplay&>(lcd_display)
      : static_cast<IUiDisplay&>(serial_display);

  // Discover the optional project pool. Both adapters validate the exact
  // partition type/subtype/label before exposing it; registry loading is read-only.
  const esp_partition_t* project_pool = esp_partition_find_first(
      ESP_PARTITION_TYPE_DATA, static_cast<esp_partition_subtype_t>(0x40),
      "project_pool");
  static EspPartitionProjectRegistry project_registry(project_pool);
  static EspPartitionProjectImageStore project_images(project_pool);
  const bool project_extents_ready = project_registry.ready() &&
      project_images.restoreFromRegistry(project_registry);
  if (project_extents_ready) {
    StorageSnapshot snapshot{};
    if (project_images.snapshot(snapshot)) {
      ESP_LOGI(kTag, "Project pool ready: total=%llu used=%llu free=%llu projects=%u",
          static_cast<unsigned long long>(snapshot.total_bytes),
          static_cast<unsigned long long>(snapshot.used_bytes),
          static_cast<unsigned long long>(snapshot.free_bytes),
          static_cast<unsigned>(snapshot.installed_project_count));
    }
  } else {
    ESP_LOGI(kTag, "Project pool unavailable or no valid registry; no flash writes attempted.");
  }

  // Catalog installability is constrained by the largest currently free
  // contiguous extent, not only by the global image-format ceiling.
  static CatalogProjectProvider catalog_provider(
      catalog_repository, catalog_refresh_source, catalog_repository,
      catalog_board_mask, &project_images);
  StorageSnapshot ui_storage_snapshot{};
  const bool ui_storage_available =
      project_extents_ready && project_images.snapshot(ui_storage_snapshot);
  ui.setStorageSnapshot(ui_storage_snapshot, ui_storage_available);

  // Journal access is confined to the explicitly provisioned bootctl
  // partition. A completely blank two-sector journal may be initialized;
  // existing or ambiguous contents are never erased or reformatted.
  static EspPartitionBootRecordStorage journal_storage(
      esp_partition_find_first(
          ESP_PARTITION_TYPE_DATA,
          static_cast<esp_partition_subtype_t>(0x41), "bootctl"));
  static BootControlStore boot_store(journal_storage);
  static BootControlService boot_control(boot_store);
  bool boot_journal_ready = false;
  if (!journal_storage.ready()) {
    ESP_LOGI(kTag, "BOOT HUB journal partition absent; journal remains inactive.");
  } else {
    BootRecord boot_record{};
    const auto journal_status = boot_control.load(boot_record);
    if (journal_status == BootControlServiceStatus::Ok) {
      boot_journal_ready = true;
      ui.setDefaultProject(boot_record.preferred_project_id);
      ESP_LOGI(kTag, "BOOT HUB journal loaded: sequence=%llu phase=%u",
               static_cast<unsigned long long>(boot_record.sequence),
               static_cast<unsigned>(boot_record.phase));
      if (boot_record.phase == BootPhase::Requested) {
        const auto cancelled = boot_control.cancelPendingLaunch();
        boot_journal_ready = cancelled == BootControlServiceStatus::Ok;
        ESP_LOGW(kTag, "Unconsumed project launch request cancelled: status=%u",
                 static_cast<unsigned>(cancelled));
      } else if (boot_record.phase == BootPhase::Running ||
                 boot_record.phase == BootPhase::ReturnManager) {
        const auto reconciled = boot_control.reconcilePreviousRun(
            mapBootResetReason(esp_reset_reason()), false, 2U);
        boot_journal_ready = reconciled == BootControlServiceStatus::Ok;
        ESP_LOGI(kTag, "Previous project run reconciled: status=%u reset=%u",
                 static_cast<unsigned>(reconciled),
                 static_cast<unsigned>(esp_reset_reason()));
      }
    } else {
      // Bootstrap only a completely erased two-slot journal. The storage
      // adapter refuses to initialize if either erase sector contains data.
      BootRecord initial_record{};
      const auto initialized = boot_control.initialize(initial_record);
      if (initialized == StoreStatus::Ok) {
        boot_journal_ready = true;
        ESP_LOGI(kTag, "Blank BOOT HUB journal initialized safely.");
      } else {
        ESP_LOGW(kTag, "BOOT HUB journal is not blank or cannot be initialized; boot control remains inactive (status=%u).",
                 static_cast<unsigned>(initialized));
      }
    }
  }

  // Compose the application services over the real partition-backed registry.
  // Package bytes now stream through TLS with the ESP-IDF certificate bundle;
  // the signed catalog digest is checked incrementally before registry commit.
  // Boot-control requests are journaled here. The bootloader project selector
  // remains fail-closed unless secure signed-app verification is provisioned.
  // The generic ProjectManager backup interface remains unavailable; the
  // separate USB Serial/JTAG endpoint provides project-image transport only.
  static EspIdfHttpsPackageSource package_source;
  static MbedTlsCatalogBoundImageVerifier image_verifier;
  static RepositoryProjectInstaller installer(
      package_source, image_verifier, project_registry, project_registry,
      project_images);
  // Enable the Direct prototype only when the bootloader and manager were built
  // with the same RSA signed-app policy, both journal sectors are usable, and
  // the project pool has been reconstructed from its durable registry. The
  // compile-only CI profile deliberately lacks signing gates and stays closed.
  const bool bootloader_execution_ready = bootExecutionReady({
      directSelectorEnabled(), rsaSignedAppsEnabled(),
      signedAppBootValidationEnabled(), signedAppUpdateValidationEnabled(),
      boot_journal_ready, project_extents_ready && project_pool != nullptr});
  static amir::boot_hub::RegistryProjectAvailability project_availability(
      project_registry, catalog_board_mask, bootloader_execution_ready);
  static BootControlProjectExecution project_execution(
      boot_control, project_availability, &esp_restart);
  static UnavailableProjectBackup project_backup;
  static ProjectManager project_manager(
      project_registry, catalog_provider, installer, project_execution, project_backup,
      installer);
#if defined(AMIR_BOARD_OSPI)
  static EspIdfPowerControl power_control;
  static ProjectManagerUiCommandHandler project_ui_handler(
      project_manager, ui, BoardVariant::Ospi, project_availability, &power_control);
#else
  static EspIdfPowerControl power_control;
  static ProjectManagerUiCommandHandler project_ui_handler(
      project_manager, ui, BoardVariant::Qspi, project_availability, &power_control);
#endif
  static EspIdfProjectCommandWorker project_command_worker(
      project_manager, project_ui_handler, ui);
  static UsbBackupService usb_backup_service(
      project_registry, project_registry, project_images, catalog_provider,
      image_verifier, project_command_worker);
  static UiRuntime runtime(ui, encoder, active_display, &wifi_ui, &wifi_service,
                           &project_command_worker);

  // Keep a newly selected manager image pending until the first complete
  // runtime cycle has initialized the command handler and rendered the UI.
  // A reset before that point must still be eligible for ESP-IDF rollback.
  logHeapSnapshot("after-display-and-encoder-init");
  ESP_LOGI(kTag,
           "Hardware bring-up: ATS Mini display + encoder + session-only Wi-Fi UI; credential persistence remains disabled.");

  // Track the minimum remaining stack on the existing app_main task without
  // creating another task or changing the UI scheduling cadence.
  TickType_t last_stack_report = xTaskGetTickCount();
  TickType_t runtime_last_tick = last_stack_report;
  TickType_t catalog_retry_after = 0;
  std::uint8_t catalog_retry_attempt = 0;
  bool catalog_refresh_succeeded = false;
  const bool catalog_trust_configured =
      catalog_refresh_source.configured() &&
      CONFIG_AMIR_BOOT_HUB_CATALOG_PUBLIC_KEY_PEM[0] != '\0';
  if (!catalog_trust_configured) {
    ESP_LOGW(kTag, "Online catalog refresh disabled: HTTPS URL or trusted public key is missing.");
  }

  bool manager_image_confirmation_attempted = false;
  bool usb_backup_start_attempted = false;
  for (;;) {
    const TickType_t runtime_now = xTaskGetTickCount();
    const std::uint32_t runtime_elapsed_ms =
        static_cast<std::uint32_t>((runtime_now - runtime_last_tick) * portTICK_PERIOD_MS);
    runtime_last_tick = runtime_now;
    runtime.step(runtime_elapsed_ms);

    if (!usb_backup_start_attempted) {
      usb_backup_start_attempted = true;
      if (!usb_backup_service.start()) {
        ESP_LOGW(kTag, "USB backup endpoint unavailable; project management remains independent.");
      }
    }

    if (!manager_image_confirmation_attempted) {
      manager_image_confirmation_attempted = true;
      confirmPendingManagerImage();
    }

    const TickType_t now = xTaskGetTickCount();
    const bool retry_due = catalog_retry_after == 0 ||
        static_cast<std::int32_t>(now - catalog_retry_after) >= 0;
    if (catalog_trust_configured && !catalog_refresh_succeeded &&
        !catalog_refresh_source.inProgress() && retry_due &&
        wifi_driver.connected()) {
      const auto started = catalog_provider.refresh();
      if (catalog_coordinator.state() != CatalogRefreshState::InProgress) {
        if (catalog_retry_attempt < 255U) ++catalog_retry_attempt;
        const std::uint32_t retry_seconds =
            catalogRetryDelaySeconds(catalog_retry_attempt);
        catalog_retry_after = now + pdMS_TO_TICKS(retry_seconds * 1000U);
        ESP_LOGW(kTag, "Catalog refresh could not start: %s; retry in %u seconds.",
                 started.message.c_str(), static_cast<unsigned>(retry_seconds));
      } else {
        ESP_LOGI(kTag, "Signed catalog refresh started.");
      }
    }

    if (catalog_refresh_source.inProgress()) {
      const auto refresh_result = catalog_refresh_source.poll();
      const auto state = catalog_refresh_source.state();
      if (state == CatalogRefreshState::Ready) {
        project_ui_handler.refreshView();
        catalog_refresh_succeeded = true;
        ESP_LOGI(kTag, "Signed catalog refresh committed; repository entries=%u",
                 static_cast<unsigned>(catalog_repository.size()));
      } else if (state == CatalogRefreshState::Failed ||
                 state == CatalogRefreshState::Cancelled) {
        if (catalog_retry_attempt < 255U) ++catalog_retry_attempt;
        const std::uint32_t retry_seconds =
            catalogRetryDelaySeconds(catalog_retry_attempt);
        catalog_retry_after = now + pdMS_TO_TICKS(retry_seconds * 1000U);
        ESP_LOGW(kTag, "Signed catalog refresh failed: %s; retry in %u seconds.",
                 refresh_result.message.c_str(), static_cast<unsigned>(retry_seconds));
      }
    }

    if ((now - last_stack_report) >= pdMS_TO_TICKS(1000)) {
      const UBaseType_t free_stack_bytes = uxTaskGetStackHighWaterMark(nullptr);
      ESP_LOGI(kTag, "app_main stack high-water: %u bytes free",
               static_cast<unsigned>(free_stack_bytes));
      if (free_stack_bytes < 512U) {
        ESP_LOGW(kTag, "app_main stack margin is below 512 bytes.");
      }
      last_stack_report = now;
    }

    vTaskDelay(pdMS_TO_TICKS(5));
  }
}
