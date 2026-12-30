# BOOT HUB Static Memory Audit

**Audit date:** 2026-12-28  
**Baseline commit:** `a2dff223fe165cd08310f662e99b12770d3efb18`  
**Current commit:** `0a8da255f325952a94dbcb9a69eff1e8f982d233`  
**Build:** ESP-IDF 5.5.6, OSPI and QSPI profiles

## 1. Wi-Fi scan stack result

The bounded scan result array was moved from the local frame of
`EspIdfWifiDriver::pollScan()` into the static-lifetime driver object owned by
`app_main()`.

| Profile | Before | After | Reduction |
|---|---:|---:|---:|
| OSPI | 3,040 B | 80 B | 2,960 B |
| QSPI | 3,040 B | 80 B | 2,960 B |

The per-function compiler stack report therefore shows a 97.4% reduction for
this function. This is a static frame measurement, not a runtime task
high-water measurement.

## 2. Where the buffer cost landed

The driver object has static lifetime in `app_main()`. The map files show the
additional object storage in internal DRAM's `.dram0.data` section:

| Profile | Before `.dram0.data` | After `.dram0.data` | Delta |
|---|---:|---:|---:|
| OSPI | 0x5330 | 0x5EB0 | +0xB80 (2,944 B) |
| QSPI | 0x50EC | 0x5C6C | +0xB80 (2,944 B) |

The `.dram0.bss` sizes did not increase:

- OSPI: 0x4838 before and after.
- QSPI: 0x4830 before and after.

The BSS start/end addresses moved upward by 0xB80 because the preceding
initialized-data section grew. Calling this a BSS increase would be incorrect.

The linker heap low-start symbol also moved upward by 0xB80:

| Profile | Baseline `_heap_low_start` | Current `_heap_low_start` |
|---|---:|---:|
| OSPI | 0x3FCA4D68 | 0x3FCA58E8 |
| QSPI | 0x3FCA4820 | 0x3FCA53A0 |

This represents 2,944 fewer bytes before the linker-defined low-heap start.
It is not a measurement of runtime free heap: ESP-IDF heap regions, reserved
memory, allocations, fragmentation, and initialization all affect the actual
runtime figures.

The new member resides in internal DRAM, not PSRAM. The build/linker checks
passed for both profiles.

## 3. Binary size

| Profile | Baseline app BIN | Current app BIN | Delta |
|---|---:|---:|---:|
| OSPI | 858,368 B | 861,360 B | +2,992 B |
| QSPI | 857,072 B | 860,064 B | +2,992 B |

## 4. Main-task stack context

Both profiles configure `CONFIG_ESP_MAIN_TASK_STACK_SIZE=3584` bytes.

Selected compiler-reported static frames in the current build:

| Function | Static frame |
|---|---:|
| `app_main()` | 48 B |
| `UiRuntime::step()` | 704 B |
| `UiDisplayRenderer::render()` | 848 B |
| `UiDisplayRenderer::renderWifi()` | 720 B |
| `PersianText::shape()` | 1,088 B |
| `PersianText::visualOrder()` | 1,344 B |
| `EspIdfWifiDriver::initialize()` | 192 B |
| `EspIdfWifiDriver::pollScan()` | 80 B |

These are individual function frames. They must not be added indiscriminately:
only simultaneously active frames in a real call path contribute to peak
stack use. The Persian renderer path deserves runtime high-water measurement
because the main task stack is 3,584 bytes and display-driver/library frames
also contribute.

## 5. Runtime measurements still required

The CI artifact cannot measure live heap or FreeRTOS stack high-water marks.
Before accepting the memory budget for hardware use, capture on the actual
board, for both OSPI and QSPI where applicable:

1. Internal heap total/free/largest/minimum before display initialization.
2. The same values after display and encoder initialization.
3. The same values after first Wi-Fi initialization and after a completed scan.
   Firmware now emits these two snapshots from `EspIdfWifiDriver` as
   `after-wifi-driver-init` and `after-wifi-scan-results`; capture the serial
   output on the actual board and compare it with the earlier app_main snapshots.
4. `uxTaskGetStackHighWaterMark(nullptr)` after normal UI rendering in both
   English and Persian, and after Wi-Fi scan results are displayed.
5. The same measurements during the most memory-intensive supported UI path.

The existing `logHeapSnapshot()` calls in `app_main()` cover pre-display
initialization and post-display/encoder initialization. The Wi-Fi driver now
adds bounded snapshots after driver initialization and after scan-result
collection. These are instrumentation points only; no runtime values are
available until the board is exercised and serial logs are captured.

Do not increase task stack or move this buffer to PSRAM based only on static
frame estimates. First obtain runtime high-water data, then make the smallest
change justified by measurements.

## 6. Scope and safety

This audit is based on CI artifacts only. It does not authorize or perform:

- flash writes, erases, or partition-table changes;
- changes to OTA metadata or boot destination;
- physical journal placement;
- hardware flashing or testing.

The scan buffer remains bounded at 32 records. The PR remains unmerged.


## 7. Runtime telemetry added (2026-12-30)

The manager task already reports its own stack high-water mark once per
second. The USB Serial/JTAG task now samples its high-water mark after each
successfully received frame and logs only the initial value or a new low-water
mark that is at least 128 bytes lower than the previous report. The project
worker samples after each completed command. Both use the current task context
and ESP-IDF's byte-based high-water API; neither creates a monitor task or
changes task stack allocation.

A warning is emitted when either worker task reports less than 512 bytes free.
These are runtime telemetry hooks, not runtime measurements: actual values
will only be available from serial logs on physical hardware while exercising
USB backup/restore and project operations. CI cannot substitute for that
measurement.

Heap telemetry now has four code-level checkpoints: before display init,
after display/encoder init, after Wi-Fi driver init, and after Wi-Fi scan-result
collection. The last two are new instrumentation points; their actual values
remain a hardware-validation follow-up. No heap allocation policy, stack size,
PSRAM setting, stack-protection setting, or partition configuration was changed.
