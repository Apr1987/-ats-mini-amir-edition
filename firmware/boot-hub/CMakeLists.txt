# This directory is the standalone ESP-IDF application root.
# Configure with IDF_TARGET=esp32s3 and select exactly one board profile:
#   -DAMIR_BOARD_OSPI=1 or -DAMIR_BOARD_QSPI=1
#
# The initial UI model is host-testable. Hardware display, encoder, Wi-Fi,
# flash and boot-control backends are intentionally not wired yet.
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(amir_boot_hub)
