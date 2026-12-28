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
170-pixel panel width, X offset 35 and rotation 3. The write clock is 20 MHz.
Backlight PWM is configured at 16 kHz with 8-bit duty resolution; the actual
board-level polarity still requires verification.

## Panel identification

The original driver reads the three-byte RDDID command (0x04), then normalizes
the byte order. It configures an 8-bit dummy read before the three ID bytes.
The normalized signatures are:

| Normalized ID | Controller path | Special handling |
|---|---|---|
| 0x8181B3 | ST7789 | Standard gamma profile |
| 0x858552 | ST7789 | High-gamma command table |
| 0x009307 | GC9307 | Mirrored-panel path |

Unknown IDs currently fall back to the ST7789 path in the original firmware.
BOOT HUB exposes the decision as a platform-neutral helper, but the hardware
read sequence and panel initialization are not implemented here yet.

## ESP-IDF 5.5.6 transport design

The planned native transport uses the ESP-IDF I80 LCD peripheral:

1. Before allocating the LCD_CAM/I80 peripheral, configure the bus pins as
   GPIOs and perform the short RDDID read sequence using GPIO direction control
   and the RD pin. Restore the bus to a safe idle state afterwards.
2. Select the ST7789 or GC9307 initialization path from the normalized ID.
3. Create the write-only I80 bus with `esp_lcd_new_i80_bus()`, then create its
   panel IO with `esp_lcd_new_panel_io_i80()`.
4. Send controller commands with `esp_lcd_panel_io_tx_param()` and pixel data
   with `esp_lcd_panel_io_tx_color()`.
5. Allocate the DMA draw buffer with
   `esp_lcd_i80_alloc_draw_buffer()` so DMA burst/cache alignment is handled
   by the ESP-IDF helper.

The I80 bus configuration exposes WR, D/C and data pins, but no RD pin or
parallel read operation. Therefore RDDID must be read through GPIO before the
write-only I80 bus is initialized. This is consistent with the separate read
path in the original ATS Mini driver.

Initial buffer target: one 8-scanline RGB565 buffer:

- 320 x 8 x 2 = 5,120 bytes.
- No full-screen framebuffer (108,800 bytes).
- No double buffering until measured throughput proves it is necessary.
- Keep the buffer DMA-capable and internal initially; benchmark before changing
  its memory capability or scanline count.

The ESP-IDF API reference for the pinned version is:
https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/peripherals/lcd/i80_lcd.html

## Important implementation constraints

- The original read path changes data-pin direction and output-enable state
  before sampling the parallel bus. A replacement must not assume a generic
  SPI or serial-only panel driver is compatible.
- ST7789 initialization includes a project-specific command table, RGB order,
  inversion, gamma and offsets. These values must be preserved or validated
  against the physical panel.
- The GC9307 path shares the bus and reset pins but has its own panel class and
  window handling. It is not safe to treat it as an ordinary ST7789 without
  testing.
- GPIO 45 and GPIO 46 are ESP32-S3 strapping pins. They become normal GPIOs
  after reset, but the connected board circuitry must not disturb their reset
  strap levels.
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
9. Record transfer time, heap headroom and task stack high-water marks.

No hardware initialization or flash operation is enabled by this document.
