idf_component_register(
  SRCS "ui_controller.cpp" "catalog_repository.cpp" "ui_runtime.cpp" "ui_display_renderer.cpp" "rendered_ui_display.cpp" "display_panel.cpp" "display_id_reader.cpp" "localization.cpp" "PersianText.cpp" "text_editor.cpp" "keyboard_controller.cpp" "wifi_service.cpp" "wifi_ui_controller.cpp" "esp_idf_wifi_driver.cpp" "encoder_decoder.cpp" "esp_idf_encoder_input.cpp" "boot_record.cpp" "boot_record_fixed.cpp" "boot_control_store.cpp" "fixed_boot_control_store.cpp" "boot_policy.cpp" "app_main.cpp"
  INCLUDE_DIRS "."
  REQUIRES driver esp_rom esp_timer esp_wifi esp_event esp_netif lwip
)
if(CONFIG_AMIR_BOARD_OSPI)
  target_compile_definitions(${COMPONENT_LIB} PUBLIC AMIR_BOARD_OSPI=1)
elseif(CONFIG_AMIR_BOARD_QSPI)
  target_compile_definitions(${COMPONENT_LIB} PUBLIC AMIR_BOARD_QSPI=1)
else()
  message(FATAL_ERROR "Select an ATS Mini OSPI or QSPI profile in menuconfig.")
endif()
