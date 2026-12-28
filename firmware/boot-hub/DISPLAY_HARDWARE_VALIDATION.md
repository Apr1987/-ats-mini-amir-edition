# ATS Mini Display Hardware Validation

## Current BOOT HUB integration

BOOT HUB currently reuses the receiver's existing `LGFX` implementation from `ats-mini/Display.h`. This is intentional: preserve the already-developed ATS Mini bus handoff, RDDID panel detection and panel-specific command tables instead of creating a parallel display driver.

At startup, `app_main()`:

1. Constructs the shared `LGFX` device and calls `lcd.init()`.
2. Sets rotation 3 and clears the display.
3. Configures backlight GPIO 38 as output and drives it high.
4. Logs the detected display ID and logical dimensions.
5. Connects `LovyanGfxUiCanvas` to `RenderedUiDisplay`.
6. Uses a serial UI fallback if LCD initialization fails.

The display is integrated in the application and enabled in the current bring-up path, but it has not yet been verified on the physical BOOT HUB image. No flash writes are part of this display path.

## Confirmed from the AMIR EDITION source

The ATS Mini display is a parallel 8-bit bus, not SPI.

| Signal | ESP32-S3 GPIO |
|---|---:|
| WR | 8 |
| RD | 9 |
| RS / D-C | 7 |
| CS | 6 |
| RESET | 5 |
| D0..D7 | 39, 40, 41, 42, 45, 46, 47, 48 |
| Backlight | 38 |

Logical panel dimensions are 320 x 170. The driver configures a 170-pixel panel width, X offset 35 and rotation 3. The write clock is 20 MHz. Backlight PWM is configured at 16 kHz with 8-bit duty resolution in the receiver source; actual board-level polarity still requires physical verification.

## Panel identification

The shared driver reads the three-byte RDDID command (0x04), with an 8-bit dummy read, then normalizes the byte order.

| Normalized ID | Controller path | Special handling |
|---|---|---|
| 0x8181B3 | ST7789 | Standard gamma profile |
| 0x858552 | ST7789 | High-gamma command table |
| 0x009307 | GC9307 | Mirrored-panel path |

Unknown IDs currently fall back to the ST7789 path in the original driver. BOOT HUB logs the detected ID through `lcd.getDisplayId()`; physical panel selection and image quality still need confirmation.

## Driver reuse decision

The current path uses LovyanGFX and the existing ATS Mini-specific parallel bus class. It includes the custom read-bus direction handoff required for RDDID and the ST7789 / GC9307 panel classes.

A separate ESP-IDF `esp_lcd` I80 transport was considered, but is not being implemented alongside the working shared driver. Revisit only if hardware testing identifies a concrete incompatibility or measurable performance problem. This avoids duplicate panel initialization code and unnecessary RAM/Flash use.

## Important implementation constraints

- The original read path changes data-pin direction and output-enable state before sampling the parallel bus. Do not replace it with a generic SPI or serial-only panel driver.
- ST7789 initialization includes a project-specific command table, RGB order, inversion, gamma and offsets.
- The GC9307 path shares bus and reset pins but has its own panel class and window handling.
- GPIO 45 and GPIO 46 are ESP32-S3 strapping pins. Connected board circuitry must not disturb their reset strap levels.
- GPIO 38 backlight polarity and board-level transistor behavior still need physical verification.
- OSPI and QSPI profiles share this LCD pin map in source, but flash/PSRAM profiles remain separate.

## Validation still required on the physical ATS Mini

1. Confirm PCB revision and exact OSPI/QSPI variant.
2. Capture the logged RDDID value and confirm the selected panel class.
3. Confirm panel orientation and 320 x 170 logical dimensions.
4. Verify reset timing, WR pulse timing and read-bus direction switching.
5. Verify RGB/BGR order, inversion, offsets and gamma.
6. Verify backlight polarity and brightness control.
7. Render color bars, borders, Persian glyph samples and mixed Persian/Latin text.
8. Run repeated full-screen updates and monitor for tearing, bus contention or watchdog resets.
9. Record transfer time, heap headroom and task stack high-water marks.

The application currently initializes the display, but this checklist does not claim that any physical test has been completed.
