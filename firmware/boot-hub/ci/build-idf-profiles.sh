#!/usr/bin/env bash
set -euo pipefail

source "$IDF_PATH/export.sh"
echo "===== PINNED ESP-IDF TOOLCHAIN ====="
idf.py --version
python --version
cmake --version
ninja --version

generator="$IDF_PATH/components/partition_table/gen_esp32part.py"
tmpdir="$(mktemp -d)"
trap 'rm -rf "$tmpdir"' EXIT

verify_bootloader_hook() {
  local map_file="$1"
  local binary_file="$2"
  grep -q 'bootloader_after_init' "$map_file"
  grep -q 'bootloader_hooks_include' "$map_file"
  grep -a -q 'AMIR_BOOT_HOOK' "$binary_file"
}

for profile in 8mb 16mb; do
  case "$profile" in
    8mb) flash_size="8MB" ;;
    16mb) flash_size="16MB" ;;
  esac
  csv="partition-candidates/ats-mini-boot-hub-$profile.csv"
  binary="$tmpdir/$profile.bin"
  roundtrip="$tmpdir/$profile.roundtrip.csv"
  echo "===== ESP-IDF PARTITION GENERATOR: $profile ====="
  python "$generator" --flash-size "$flash_size" "$csv" "$binary"
  test -s "$binary"
  python "$generator" "$binary" "$roundtrip"
  grep -q '^bootctl,data,65,' "$roundtrip"
  grep -q '^project_pool,data,64,' "$roundtrip"
  grep -Eq '^factory,[[:space:]]*app,[[:space:]]*factory,[[:space:]]*0x10000,[[:space:]]*(0x300000|3M),' "$roundtrip"
  grep -Eq '^ota0,[[:space:]]*app,[[:space:]]*ota_0,[[:space:]]*0x310000,[[:space:]]*(0x140000|1280K|1.25M),' "$roundtrip"
  test "$(wc -c < "$binary")" -eq 3072
done

for profile in ospi qspi; do
  echo "===== CONFIGURE: $profile ====="
  export SDKCONFIG_DEFAULTS="$PWD/sdkconfig.$profile.defaults"
  profile_sdkconfig="$PWD/build-$profile/sdkconfig"
  idf.py -B "build-$profile" -D "SDKCONFIG=$profile_sdkconfig" set-target esp32s3

  echo "===== BUILD: $profile ====="
  idf.py -B "build-$profile" -D "SDKCONFIG=$profile_sdkconfig" build

  echo "===== VERIFIED FLASH / CPU / PSRAM CONFIG: $profile ====="
  test -s "$profile_sdkconfig"
  grep -E '^CONFIG_(ESPTOOLPY_(FLASHSIZE|FLASHMODE|FLASHFREQ)|ESP_DEFAULT_CPU_FREQ_MHZ|SPIRAM)' "$profile_sdkconfig"
  grep -qx 'CONFIG_ESPTOOLPY_FLASHSIZE="8MB"' "$profile_sdkconfig"
  grep -qx 'CONFIG_PARTITION_TABLE_CUSTOM=y' "$profile_sdkconfig"
  grep -qx 'CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="../../ats-mini/partitions.csv"' "$profile_sdkconfig"
  grep -qx '# CONFIG_AMIR_BOOT_HUB_DIRECT_EXECUTION is not set' "$profile_sdkconfig"
  python "$IDF_PATH/components/partition_table/gen_esp32part.py" "build-$profile/partition_table/partition-table.bin" "build-$profile/partition_table/roundtrip.csv"
  grep -Eq '^app0,[[:space:]]*app,[[:space:]]*ota_0,[[:space:]]*0x10000,[[:space:]]*(0x300000|3M),' "build-$profile/partition_table/roundtrip.csv"
  grep -Eq '^app1,[[:space:]]*app,[[:space:]]*ota_1,[[:space:]]*0x310000,[[:space:]]*(0x300000|3M),' "build-$profile/partition_table/roundtrip.csv"
  # ESP-IDF's generated image uses DIO for the bootloader's initial flash access;
  # the QIO capability remains selected for the runtime flash configuration.
  grep -qx 'CONFIG_ESPTOOLPY_FLASHMODE_QIO=y' "$profile_sdkconfig"
  grep -qx 'CONFIG_ESPTOOLPY_FLASHMODE="dio"' "$profile_sdkconfig"
  grep -qx 'CONFIG_ESPTOOLPY_FLASHFREQ="80m"' "$profile_sdkconfig"
  grep -qx 'CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_80=y' "$profile_sdkconfig"
  grep -qx 'CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ=80' "$profile_sdkconfig"
  grep -qx 'CONFIG_SPIRAM=y' "$profile_sdkconfig"
  grep -qx 'CONFIG_SPIRAM_USE_CAPS_ALLOC=y' "$profile_sdkconfig"
  grep -qx '# CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM is not set' "$profile_sdkconfig"
  if [ "$profile" = ospi ]; then
    grep -qx 'CONFIG_SPIRAM_MODE_OCT=y' "$profile_sdkconfig"
    grep -qx 'CONFIG_SPIRAM_SPEED_40M=y' "$profile_sdkconfig"
  else
    grep -qx 'CONFIG_SPIRAM_MODE_QUAD=y' "$profile_sdkconfig"
    grep -qx 'CONFIG_SPIRAM_SPEED_80M=y' "$profile_sdkconfig"
  fi

  candidate_image_bytes="$(wc -c < "build-$profile/amir_boot_hub.bin")"
  test "$candidate_image_bytes" -le $((0x140000))
  echo "8 MiB candidate OTA0 capacity check: $candidate_image_bytes / $((0x140000)) bytes"

  echo "===== SIZE REPORT: $profile ====="
  idf.py -B "build-$profile" size
  idf.py -B "build-$profile" size-components
  test -s "build-$profile/amir_boot_hub.map"
  fixed_record_object="build-$profile/esp-idf/main/CMakeFiles/__idf_main.dir/boot_record_fixed.cpp.obj"
  wire_object="build-$profile/esp-idf/main/CMakeFiles/__idf_main.dir/__/common/boot_record_wire.c.obj"
  test -s "$fixed_record_object"
  test -s "$wire_object"
  xtensa-esp-elf-nm -u "$fixed_record_object" | grep -q 'amir_boot_record_choose_by_sequence'
  xtensa-esp-elf-nm --defined-only "$wire_object" | grep -q 'amir_boot_record_choose_by_sequence'
  xtensa-esp-elf-nm --defined-only "$wire_object" | grep -q 'amir_boot_record_wire_choose'
  test -s "build-$profile/bootloader/bootloader.elf"
  test -s "build-$profile/bootloader/bootloader.bin"
  test -s "build-$profile/bootloader/bootloader.map"
  verify_bootloader_hook "build-$profile/bootloader/bootloader.map" "build-$profile/bootloader/bootloader.bin"
  find "build-$profile" -name '*.su' -type f -print
  test -n "$(find "build-$profile" -name '*.su' -type f -print -quit)"
  ls -lh "build-$profile/amir_boot_hub.bin" "build-$profile/amir_boot_hub.elf" "build-$profile/amir_boot_hub.map"
  ls -lh "build-$profile/bootloader/bootloader.bin" "build-$profile/bootloader/bootloader.elf" "build-$profile/bootloader/bootloader.map"
done

# Compile the complete Direct selector code path without a production signing
# key. Its runtime RSA gate remains false, so this profile is never flashable
# or eligible for project execution.
echo "===== CONFIGURE DIRECT SELECTOR COMPILE-ONLY PROFILE ====="
export SDKCONFIG_DEFAULTS="$PWD/sdkconfig.ospi.defaults;$PWD/sdkconfig.direct-compile.defaults"
direct_sdkconfig="$PWD/build-direct-compile/sdkconfig"
idf.py -B "build-direct-compile" -D "SDKCONFIG=$direct_sdkconfig" set-target esp32s3
echo "===== BUILD DIRECT SELECTOR COMPILE-ONLY PROFILE ====="
idf.py -B "build-direct-compile" -D "SDKCONFIG=$direct_sdkconfig" build
grep -qx 'CONFIG_AMIR_BOOT_HUB_DIRECT_EXECUTION=y' "$direct_sdkconfig"
grep -qx 'CONFIG_ESPTOOLPY_FLASHSIZE="16MB"' "$direct_sdkconfig"
grep -qx 'CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partition-candidates/ats-mini-boot-hub-16mb.csv"' "$direct_sdkconfig"
test -s "build-direct-compile/bootloader/bootloader.elf"
test -s "build-direct-compile/bootloader/bootloader.bin"
test -s "build-direct-compile/bootloader/bootloader.map"
verify_bootloader_hook "build-direct-compile/bootloader/bootloader.map" "build-direct-compile/bootloader/bootloader.bin"
test -s "build-direct-compile/amir_boot_hub.bin"
direct_bootloader_bytes=$(wc -c < "build-direct-compile/bootloader/bootloader.bin")
if [ "$direct_bootloader_bytes" -gt $((0x7000)) ]; then
  echo "Direct bootloader image exceeds the 0x7000-byte region before the partition table."
  exit 1
fi
idf.py -B "build-direct-compile" size
ls -lh "build-direct-compile/amir_boot_hub.bin" "build-direct-compile/bootloader/bootloader.bin"

for profile in ospi qspi; do
  echo "===== CONFIGURE ROLLBACK CANDIDATE: $profile ====="
  export SDKCONFIG_DEFAULTS="$PWD/sdkconfig.$profile.defaults;$PWD/sdkconfig.rollback-candidate.defaults"
  candidate_sdkconfig="$PWD/build-rollback-$profile/sdkconfig"
  idf.py -B "build-rollback-$profile" -D "SDKCONFIG=$candidate_sdkconfig" set-target esp32s3

  echo "===== BUILD ROLLBACK CANDIDATE: $profile ====="
  idf.py -B "build-rollback-$profile" -D "SDKCONFIG=$candidate_sdkconfig" build

  echo "===== VERIFY CANDIDATE CONFIG: $profile ====="
  test -s "$candidate_sdkconfig"
  grep -qx 'CONFIG_ESPTOOLPY_FLASHSIZE="16MB"' "$candidate_sdkconfig"
  grep -qx 'CONFIG_PARTITION_TABLE_CUSTOM=y' "$candidate_sdkconfig"
  grep -qx 'CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partition-candidates/ats-mini-boot-hub-16mb.csv"' "$candidate_sdkconfig"
  grep -qx 'CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y' "$candidate_sdkconfig"
  grep -qx '# CONFIG_AMIR_BOOT_HUB_DIRECT_EXECUTION is not set' "$candidate_sdkconfig"
  if [ "$profile" = ospi ]; then
    grep -qx 'CONFIG_AMIR_BOARD_OSPI=y' "$candidate_sdkconfig"
    grep -qx '# CONFIG_AMIR_BOARD_QSPI is not set' "$candidate_sdkconfig"
  else
    grep -qx '# CONFIG_AMIR_BOARD_OSPI is not set' "$candidate_sdkconfig"
    grep -qx 'CONFIG_AMIR_BOARD_QSPI=y' "$candidate_sdkconfig"
  fi

  echo "===== VERIFY PARTITION TABLE AND IMAGE SIZE: $profile ====="
  python "$IDF_PATH/components/partition_table/gen_esp32part.py" "build-rollback-$profile/partition_table/partition-table.bin" "$PWD/build-rollback-$profile/partition_table/roundtrip.csv" --extra-partition-subtypes "data,bootctl,0x41" "data,project_pool,0x40"
  python "$PWD/../../tools/boot-hub/partition_audit.py" --csv "build-rollback-$profile/partition_table/roundtrip.csv" --flash-mb 16 --factory-manager-image "build-rollback-$profile/amir_boot_hub.bin"
  python "$PWD/../../tools/boot-hub/partition_audit.py" --csv "partition-candidates/ats-mini-boot-hub-8mb.csv" --flash-mb 8 --factory-manager-image "build-rollback-$profile/amir_boot_hub.bin"

  # The experimental 8 MiB candidate has a 3 MiB Factory partition and
  # a 1.25 MiB OTA0 rollback slot. Validate the real manager image against
  # both app slots; the auditor rejects the candidate if either slot is short.
  python "$PWD/../../tools/boot-hub/partition_audit.py" \
    --csv "partition-candidates/ats-mini-boot-hub-8mb.csv" \
    --flash-mb 8 \
    --factory-manager-image "build-rollback-$profile/amir_boot_hub.bin" \
    > "$tmpdir/8mb-$profile-manager-fit.log"
  grep -q '^Flash 0x800000: VALID  grep -Eq '^factory,[[:space:]]*app,[[:space:]]*factory,[[:space:]]*0x10000,[[:space:]]*(0x300000|3M),' "build-rollback-$profile/partition_table/roundtrip.csv"
  grep -Eq '^ota0,[[:space:]]*app,[[:space:]]*ota_0,[[:space:]]*0x310000,[[:space:]]*(0x140000|1280K|1.25M),' "build-rollback-$profile/partition_table/roundtrip.csv"
  test -s "build-rollback-$profile/bootloader/bootloader.bin"
  test -s "build-rollback-$profile/bootloader/bootloader.map"
  verify_bootloader_hook "build-rollback-$profile/bootloader/bootloader.map" "build-rollback-$profile/bootloader/bootloader.bin"
  test -s "build-rollback-$profile/amir_boot_hub.bin"
  idf.py -B "build-rollback-$profile" size
  idf.py -B "build-rollback-$profile" size-components
  ls -lh "build-rollback-$profile/amir_boot_hub.bin" "build-rollback-$profile/bootloader/bootloader.bin"
done
 "$tmpdir/8mb-$profile-manager-fit.log"
  cat "$tmpdir/8mb-$profile-manager-fit.log"
  grep -Eq '^factory,[[:space:]]*app,[[:space:]]*factory,[[:space:]]*0x10000,[[:space:]]*(0x300000|3M),' "build-rollback-$profile/partition_table/roundtrip.csv"
  grep -Eq '^ota0,[[:space:]]*app,[[:space:]]*ota_0,[[:space:]]*0x310000,[[:space:]]*(0x140000|1280K|1.25M),' "build-rollback-$profile/partition_table/roundtrip.csv"
  test -s "build-rollback-$profile/bootloader/bootloader.bin"
  test -s "build-rollback-$profile/bootloader/bootloader.map"
  verify_bootloader_hook "build-rollback-$profile/bootloader/bootloader.map" "build-rollback-$profile/bootloader/bootloader.bin"
  test -s "build-rollback-$profile/amir_boot_hub.bin"
  idf.py -B "build-rollback-$profile" size
  idf.py -B "build-rollback-$profile" size-components
  ls -lh "build-rollback-$profile/amir_boot_hub.bin" "build-rollback-$profile/bootloader/bootloader.bin"
done
