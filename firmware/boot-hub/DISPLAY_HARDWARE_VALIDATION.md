# ATS Mini Display Hardware Validation

## Confirmed from the AMIR EDITION source

The current ATS Mini display implementation is a parallel 8-bit bus, not SPI.
The source configures LovyanGFX with this shared ATS Mini pin map:

| Signal | ESP32-S3 GPIO |
|---|---:|
| WR | 8 |
| RD | 9 |
| RS / D-C | 7 |
| CS | 6 |
| RESET | 5 |
| D0..D7 | 39, 40, 41, 42, 45, 46, 47, 48 |
| Backlight | 38 |

Logical panel dimensions are 320 x 170. The original source configures a
170-pixel panel width and X offset 35 for its internal panel geometry.

## Panel identification

The original driver reads the three-byte RDDID command (0x04), then normalizes
the byte order. The normalized signatures are:

| Normalized ID | Controller path | Special handling |
|---|---|---|
| 0x8181B3 | ST7789 | Standard gamma profile |
| 0x858552 | ST7789 | High-gamma command table |
| 0x009307 | GC9307 | Mirrored-panel path |

Unknown IDs currently fall back to the ST7789 path in the original firmware.
BOOT HUB exposes the decision as a platform-neutral helper, but the hardware
read sequence and panel initialization are not implemented here yet.

## Important implementation constraints

- The parallel bus read path in the original source overrides GPIO output-enable
  handling before sampling the data pins. A replacement must not assume a
  generic SPI or serial-only panel driver is compatible.
- ST7789 initialization includes a project-specific command table, RGB order,
  inversion, gamma and offsets. These values must be preserved or validated
  against the physical panel.
- The GC9307 path shares the bus and reset pins but has its own panel class and
  window handling. It is not safe to treat it as an ordinary ST7789 without
  testing.
- GPIO 38 backlight polarity and any board-level transistor behavior still
  need physical verification.
- OSPI and QSPI firmware profiles currently share this LCD pin map in source,
  but flash/PSRAM profiles remain separate.

## Validation still required on the physical ATS Mini

1. Confirm PCB revision and the exact OSPI/QSPI variant.
2. Read and log the normalized RDDID value.
3. Confirm panel controller selection and orientation.
4. Verify reset timing, WR pulse timing and read-bus direction switching.
5. Verify RGB/BGR order, inversion, offsets and gamma.
6. Verify backlight polarity and brightness control.
7. Render color bars, borders, Persian glyph samples and mixed Persian/Latin text.
8. Run repeated full-screen updates and monitor for tearing, bus contention or
   watchdog resets.

No hardware initialization or flash operation is enabled by this document.
