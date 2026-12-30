idf_component_register(SRCS "hooks.c" "project_boot_selector.c" "${CMAKE_CURRENT_LIST_DIR}/../../common/boot_record_wire.c"
    INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../common")

# The bootloader build exposes bootloader_support's private headers only to
# its own component. This hook intentionally consumes the same pinned ESP-IDF
# 5.5.6 bootloader APIs, so add the matching include roots explicitly.
target_include_directories(${COMPONENT_LIB} PRIVATE
    "$ENV{IDF_PATH}/components/bootloader_support/include"
    "$ENV{IDF_PATH}/components/bootloader_support/bootloader_flash/include"
    "$ENV{IDF_PATH}/components/bootloader_support/private_include"
    "$ENV{IDF_PATH}/components/spi_flash/include"
    "$ENV{IDF_PATH}/components/hal/include"
    "$ENV{IDF_PATH}/components/hal/esp32s3/include"
    "$ENV{IDF_PATH}/components/hal/platform_port/include"
)

# Generate static stack-usage reports only; no runtime behavior is changed.
target_compile_options(${COMPONENT_LIB} PRIVATE -fstack-usage)
