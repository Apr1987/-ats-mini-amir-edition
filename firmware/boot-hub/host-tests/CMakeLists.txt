cmake_minimum_required(VERSION 3.16)
project(amir_boot_hub_ui_model LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(boot_hub_ui_model ../main/ui_controller.cpp ../main/ui_runtime.cpp ../main/ui_display_renderer.cpp ../main/rendered_ui_display.cpp ../main/encoder_decoder.cpp ../main/localization.cpp ../main/PersianText.cpp ../main/text_editor.cpp ../main/keyboard_controller.cpp ../main/wifi_service.cpp ../main/wifi_ui_controller.cpp ../main/boot_record.cpp ../main/boot_control_store.cpp)
target_include_directories(boot_hub_ui_model PUBLIC ../main)

add_executable(boot_hub_ui_tests ../tests/ui_controller_tests.cpp)
target_link_libraries(boot_hub_ui_tests PRIVATE boot_hub_ui_model)
target_compile_definitions(boot_hub_ui_tests PRIVATE AMIR_BOARD_OSPI=1)

add_executable(boot_hub_localization_tests ../tests/localization_tests.cpp)
target_link_libraries(boot_hub_localization_tests PRIVATE boot_hub_ui_model)

add_executable(boot_hub_keyboard_utf8_tests ../tests/keyboard_utf8_tests.cpp)
target_link_libraries(boot_hub_keyboard_utf8_tests PRIVATE boot_hub_ui_model)

add_executable(boot_hub_persian_text_tests ../tests/persian_text_tests.cpp)
target_link_libraries(boot_hub_persian_text_tests PRIVATE boot_hub_ui_model)

add_executable(boot_hub_text_editor_tests ../tests/text_editor_tests.cpp)
target_link_libraries(boot_hub_text_editor_tests PRIVATE boot_hub_ui_model)

add_executable(boot_hub_keyboard_controller_tests ../tests/keyboard_controller_tests.cpp)
target_link_libraries(boot_hub_keyboard_controller_tests PRIVATE boot_hub_ui_model)

add_executable(boot_hub_wifi_service_tests ../tests/wifi_service_tests.cpp)
target_link_libraries(boot_hub_wifi_service_tests PRIVATE boot_hub_ui_model)

add_executable(boot_hub_wifi_ui_tests ../tests/wifi_ui_controller_tests.cpp)
target_link_libraries(boot_hub_wifi_ui_tests PRIVATE boot_hub_ui_model)

add_executable(boot_hub_runtime_tests ../tests/ui_runtime_tests.cpp)
target_link_libraries(boot_hub_runtime_tests PRIVATE boot_hub_ui_model)

add_executable(boot_hub_encoder_tests ../tests/encoder_decoder_tests.cpp)
target_link_libraries(boot_hub_encoder_tests PRIVATE boot_hub_ui_model)

add_executable(boot_hub_display_renderer_tests ../tests/ui_display_renderer_tests.cpp)
target_link_libraries(boot_hub_display_renderer_tests PRIVATE boot_hub_ui_model)

add_executable(boot_hub_rendered_display_tests ../tests/rendered_ui_display_tests.cpp)
target_link_libraries(boot_hub_rendered_display_tests PRIVATE boot_hub_ui_model)

add_executable(boot_hub_boot_record_tests ../tests/boot_record_tests.cpp)
add_executable(boot_hub_boot_store_tests ../tests/boot_control_store_tests.cpp)
target_link_libraries(boot_hub_boot_store_tests PRIVATE boot_hub_ui_model)
target_link_libraries(boot_hub_boot_record_tests PRIVATE boot_hub_ui_model)

enable_testing()
add_test(NAME boot_hub_ui_tests COMMAND boot_hub_ui_tests)
add_test(NAME boot_hub_localization_tests COMMAND boot_hub_localization_tests)
add_test(NAME boot_hub_keyboard_utf8_tests COMMAND boot_hub_keyboard_utf8_tests)
add_test(NAME boot_hub_persian_text_tests COMMAND boot_hub_persian_text_tests)
add_test(NAME boot_hub_text_editor_tests COMMAND boot_hub_text_editor_tests)
add_test(NAME boot_hub_keyboard_controller_tests COMMAND boot_hub_keyboard_controller_tests)
add_test(NAME boot_hub_wifi_service_tests COMMAND boot_hub_wifi_service_tests)
add_test(NAME boot_hub_wifi_ui_tests COMMAND boot_hub_wifi_ui_tests)
add_test(NAME boot_hub_runtime_tests COMMAND boot_hub_runtime_tests)
add_test(NAME boot_hub_encoder_tests COMMAND boot_hub_encoder_tests)
add_test(NAME boot_hub_display_renderer_tests COMMAND boot_hub_display_renderer_tests)
add_test(NAME boot_hub_rendered_display_tests COMMAND boot_hub_rendered_display_tests)
add_test(NAME boot_hub_boot_record_tests COMMAND boot_hub_boot_record_tests)
add_test(NAME boot_hub_boot_store_tests COMMAND boot_hub_boot_store_tests)
