# Embed the canonical, non-installable catalog as an offline information fallback.
# configure_file gives the linker a stable basename for the generated symbols.
configure_file(
  "${CMAKE_CURRENT_LIST_DIR}/../../../boot-hub/catalog.json"
  "${CMAKE_CURRENT_BINARY_DIR}/catalog_seed.json"
  COPYONLY
)

idf_component_register(
  SRCS "ui_controller.cpp" "catalog_repository.cpp" "catalog_refresh_coordinator.cpp" "esp_idf_catalog_sequence_store.cpp" "esp_idf_catalog_document_transport.cpp" "esp_idf_catalog_document_decoder.cpp" "esp_idf_package_image_verifier.cpp" "esp_idf_https_package_source.cpp" "catalog_project_provider.cpp" "project_manager.cpp" "project_manager_ui_command_handler.cpp" "power_control.cpp" "esp_idf_project_command_worker.cpp" "repository_project_installer.cpp" "ui_runtime.cpp" "ui_display_renderer.cpp" "rendered_ui_display.cpp" "lovyan_gfx_ui_canvas.cpp" "localization.cpp" "${CMAKE_CURRENT_LIST_DIR}/../../../ats-mini/PersianText.cpp" "${CMAKE_CURRENT_LIST_DIR}/../../../ats-mini/PersianArabicFont.cpp" "text_editor.cpp" "keyboard_controller.cpp" "wifi_service.cpp" "wifi_ui_controller.cpp" "esp_idf_wifi_driver.cpp" "encoder_decoder.cpp" "esp_idf_encoder_input.cpp" "boot_record.cpp" "boot_record_fixed.cpp" "boot_control_store.cpp" "fixed_boot_control_store.cpp" "esp_partition_boot_record_storage.cpp" "project_extent_allocator.cpp" "esp_partition_project_image_store.cpp" "registry_bank_codec.cpp" "esp_partition_project_registry.cpp" "boot_policy.cpp" "boot_control_service.cpp" "boot_control_project_execution.cpp" "usb_backup_service.cpp" "app_main.cpp" "${CMAKE_CURRENT_LIST_DIR}/../common/boot_record_wire.c"
  INCLUDE_DIRS "." "${CMAKE_CURRENT_LIST_DIR}/../../../ats-mini" "${CMAKE_CURRENT_LIST_DIR}/../common"
  REQUIRES app_update driver esp_driver_usb_serial_jtag heap nvs_flash spi_flash esp_rom esp_timer esp_wifi esp_event esp_netif lwip lovyan_gfx esp_http_client mbedtls json
  EMBED_TXTFILES "${CMAKE_CURRENT_BINARY_DIR}/catalog_seed.json"
)
# Emit GCC .su reports for static per-function stack analysis. This flag
# generates diagnostics only; it does not change the generated code.
target_compile_options(${COMPONENT_LIB} PRIVATE -fstack-usage)
# Reuse ATS Mini's Persian text engine with the bounded-stack run traversal.
target_compile_definitions(${COMPONENT_LIB} PRIVATE AMIR_PERSIAN_TEXT_LOW_STACK=1 AMIR_PERSIAN_TEXT_BOOT_HUB_GLYPHS=1)

if(CONFIG_AMIR_BOARD_OSPI)
  target_compile_definitions(${COMPONENT_LIB} PUBLIC AMIR_BOARD_OSPI=1)
elseif(CONFIG_AMIR_BOARD_QSPI)
  target_compile_definitions(${COMPONENT_LIB} PUBLIC AMIR_BOARD_QSPI=1)
else()
  message(FATAL_ERROR "Select an ATS Mini OSPI or QSPI profile in menuconfig.")
endif()
