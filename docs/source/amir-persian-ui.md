# Persian UI localization

## Implemented

AMIR EDITION now has a bilingual language setting (English/Persian), persisted in the existing settings Preferences namespace. The exact-key translation catalog contains 195 entries and covers the main menu, common settings and values, theme labels, Wi-Fi picker and keyboard prompts, Smart Scan labels, About help, and selected OTA/DSP/DX status messages. Unknown strings intentionally fall back to their original English text.

Persian rendering is integrated into the receiver UI rather than being limited to the keyboard. The drawing helpers use the bundled U8g2 Arabic glyph data through LovyanGFX, contextual shaping, a bounded RTL visual-order pass, and right-aligned measurement/drawing. Farsi Yeh is normalized to the Yeh presentation forms supported by the bundled font. The current font subset uses the same presentation-form code points for Farsi Yeh and Arabic Yeh; this is a glyph-coverage compatibility choice, not a distinct Unicode identity. Shared Persian draw helpers use a smaller 0.88× scale and top-edge anchors; measurement applies the same scale so clipping and keyboard cursor placement remain consistent. Arabic-script RDS station names, long station labels, radio text, and program information use this path when detected. Broadcast content is rendered, not translated.

## Text handling and font

`PersianText.cpp` provides allocation-free UTF-8 validation, contextual forms for common Arabic/Persian letters, Persian-specific letters (including Peh, Tcheh, Jeh, Persian Kaf, Gaf, and Farsi Yeh), ZWNJ joining breaks, combining-mark preservation, and a bounded visual-order helper. English and numeric runs are retained in left-to-right order.

The visual-order helper is a constrained UI implementation, not a complete Unicode Bidirectional Algorithm (UAX #9). Complex mixed-direction paragraphs, uncommon Arabic characters, and arbitrary scripts are not guaranteed. The vendored `u8g2_font_unifont_t_arabic` subset and its license notices are in `ats-mini/PersianArabicFont.cpp` and `ats-mini/PersianArabicFont-LICENSE.txt`.

## Coverage and layout

- Main menu, common settings, setting values, and theme labels.
- Operation status and zoomed message overlays.
- Smart Scan review labels and compact live RSSI/SNR summaries.
- Wi-Fi access-point picker, keyboard prompts, and dynamic network status prefixes.
- About/QR help instructions.
- Arabic/Persian-script RDS station names and broadcast text.

The 88-pixel sidebar uses deliberately shortened Persian labels. Technical identifiers such as AM, FM, USB, LSB, SSB, MHz, kHz, RSSI, SNR, UTC, band names, protocol names, and measured values remain unchanged where translation would reduce clarity. Dynamic SSIDs, host names, IP addresses, station names, frequencies, and measurement values are data and are preserved.

## Automated checks

Native tests cover representative contextual shaping, Farsi Yeh normalization and Arabic Yeh input handling, ZWNJ, Latin passthrough, mixed Persian/Latin ordering, malformed UTF-8, output-capacity failure, language selection, known translations, English fallback, and dynamic network/status prefixes. The repository's latest recorded unit-test workflow completed successfully for the current development commit.

## Remaining validation

The following are still required before calling Persian UI release-ready:

1. Verify every emitted glyph, including the normalized Persian Yeh forms, on the physical display.
2. Check actual text width, baselines, clipping, and mixed-direction cursor behavior on the physical 320 × 170 display.
3. Exercise the language toggle across every menu, overlay, memory label, and Arabic-script RDS screen.
4. Confirm English mode remains visually unchanged.
5. Complete a successful firmware build for the receiver's `esp32s3-ospi` profile and perform on-device testing.

Do not describe the constrained RTL pass as full Unicode bidi support. Do not treat successful native tests as proof of LCD rendering quality.
