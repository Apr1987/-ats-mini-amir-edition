# AMIR EDITION

An experimental, bilingual (Persian/English) enhancement track for ATS Mini.

## Baseline

- Upstream project: https://github.com/esp32-si4732/ats-mini
- Baseline: upstream release tag `v2.51`, resolved to commit `a8c3fda0dded4b0460c343e43f5d277c48db1611` (also the parent of the fork's initial `main` commit).
- Development branch: `amir-edition`
- Target hardware reported by the owner: ATS Mini V4, ESP32-S3-WROOM-1 N16R8, SI4732 receiver, 320x170 display.

The upstream project remains untouched. All work in this repository is isolated on this fork and branch.

## Product goals

1. Preserve existing receiver behavior and features.
2. Add a modern, bilingual interface without reducing readability on the 320x170 display.
3. Add a stepped-frequency spectrum view based on sequential SI4732 measurements. This is not a simultaneous wideband SDR FFT.
4. Add a configurable scanner that can pause on candidate signals and let the user resume or store a frequency.
5. Add a reception log containing timestamp (when valid), band, frequency, mode, RSSI/SNR where available, and user notes.
6. Add DX assistance based on measured reception history and curated schedule/reference data. Do not claim propagation prediction from RSSI alone.
7. Add concise Persian/English learning cards explaining bands, modes, bandwidth, signal metrics, and safe operating practices.

## Engineering constraints

- Follow upstream `AGENTS.md` and `docs/source/development.md` before changing firmware code.
- Keep radio control, display rendering, persistence, and educational content in separate modules.
- Keep time-consuming scans cooperative and cancellable; never block normal receiver controls for long periods.
- Bound history storage and write it in batches to limit flash wear.
- Treat RSSI/SNR as receiver-reported indicators, not calibrated field-strength measurements.
- Preserve the existing upstream board profiles until the exact board/flash configuration is verified against the device and build workflow. Do not infer the Arduino `FlashSize` setting from the module marketing code alone.
- No firmware image is considered installable until it builds successfully for the exact board profile and is tested on hardware.

## Delivery sequence

### Phase 0 - repository and baseline
- Keep the upstream baseline intact.
- Establish this development branch and document the intended scope.

### Phase 1 - Smart Spectrum
- [x] Inspect the existing sequential SI4732 scan engine and its RSSI/SNR measurements.
- [x] Add local-peak detection using neighbouring RSSI samples, a minimum prominence, and a minimum SNR reading.
- [x] Mark detected peaks on the existing scan graph.
- [x] Retain up to 12 completed 200-point sweeps in PSRAM and render a compact same-window waterfall above the current trace.
- [x] Smart shortwave scanner software: configurable start/end range, frequency step, dwell time, RSSI/SNR thresholds, cooperative non-blocking scan state machine, peak candidate ranking and deduplication, readable DX candidate review, live signal-quality preview, pause/cancel with tuning and mute restoration, and saving selected candidates to memory. The legacy 200-point spectrum graph remains a separate fixed-window feature; configurable controls belong to Smart Scan.
- [ ] Hardware acceptance: validate scan cancellation and restoration of normal tuning/audio.

### Phase 2 - Intelligent Scanner
- [x] Add a cooperative SI4732 scanner that advances from the main loop without a full-band blocking sweep.
- [x] Add conservative RSSI/SNR gates, neighbouring-sample prominence, candidate merging, pause/resume, and stop.
- [x] Add a bounded candidate review list with encoder navigation and explicit save-to-empty-memory; dismissing review leaves unsaved candidates out of persistent memory.
- [x] Make resume retune the active scan point before taking a measurement, avoiding stale tune results after a pause.
- [x] Add a short signal-settling interval after each confirmed tune before RSSI/SNR sampling.
- [x] Add live progress percentage, current frequency, completed sample count, and pause indication.
- [x] Add direct candidate audition with live RSSI/SNR sampling during review.
- [x] Add persistent user-configurable RSSI/SNR thresholds, scan step, settling dwell, and start/end range controls in Settings.
- [x] Inspect the existing graph scan and band-range sweep APIs; document the scanner state machine and hardware acceptance criteria in `docs/source/amir-intelligent-scanner.md`.

### Phase 3 - Reception History
- [x] Add a versioned, bounded 128-entry LittleFS ring with UTC timestamp, frequency, band, mode, RSSI, and SNR.
- [x] Collect only after a stable five-second tune; buffer up to four entries and flush periodically.
- [x] Add an authenticated bilingual web history browser.
- [x] Add authenticated JSON and CSV export endpoints.
- [x] Add browser-local notes to displayed history records and include them in an optional CSV export; receiver flash schema remains unchanged.
- [ ] Hardware acceptance: validate persistence, flash-wear behavior and recovery after interrupted writes.

### Phase 4 - DX and Learning
- [x] Add an authenticated Smart Antenna Assistant with live receiver telemetry, five-reading user-started batches sampled at 1.5-second intervals, same-frequency/band/mode comparisons, browser-local test storage, variation ranges, batch-level comparison, cautious provisional SNR verdicts, and CSV export.
- [ ] Hardware acceptance: validate the live endpoint and controlled antenna comparison workflow on ATS Mini V4.
- [x] Add a bilingual interactive web learning page with six practical lessons and knowledge checks.
- [x] Add six bilingual on-device learning cards and a context-aware Signal Coach using live mode/band/RSSI/SNR snapshots; suggestions never retune or alter receiver settings.
- [ ] Hardware acceptance: validate Persian text fit, advice thresholds, font coverage and screen refresh on ATS Mini V4.
- [x] Add an initial DX discovery dashboard based on measured reception history, including strongest SNR/RSSI observations and repeat-frequency summaries.
- [x] Correlate reception observations with trusted broadcast schedules; keep propagation references clearly separate from measured reception data.
- Separate measured facts from estimates and reference schedules.

## Current status

The development branch contains the first implementation increments for Smart Spectrum peak detection, the cooperative AM shortwave Smart Scanner, persistent Reception History, DX history analysis and EiBi schedule correlation, Smart Antenna Assistant, browser-based Learning Mode, DX favorites/station management, and the bilingual on-device keyboard and UI. These features are not all equally complete: source implementation, automated validation, and physical-device validation are tracked separately below.

- Smart Spectrum: local RSSI peak markers and a 12-row repeated-sweep waterfall are implemented. The waterfall is held in PSRAM, survives only until reboot, and displays only matching frequency windows. Configurable range/step/dwell controls and readable DX candidate review belong to the separate Smart Scanner and are implemented there. The SI4732 is sampled sequentially; this is not a simultaneous wideband SDR FFT.
- Smart Scanner: the cooperative state machine, configurable RSSI/SNR thresholds, scan step and dwell, adjacent-candidate merging, pause/resume, cancel, live progress, candidate review, live audition, and explicit save-to-memory are implemented in source. Settings are persisted separately from the receiver's main settings. It currently scans one selected AM SW band, up to 3 MHz wide; the default step is 10 kHz. Device-side tuning/audio restoration, persistence endurance, and antenna-comparison acceptance remain hardware checks.
- Reception History: a versioned 128-entry LittleFS ring, stable-tune sampling, authenticated browser, JSON/CSV export, browser-local notes/favorites, and filtering/sorting are implemented. Persistence, flash-wear behavior, and browser workflows still require device testing.
- DX: repeated reception analysis, local-hour history, EiBi active schedule correlation, queued AM tuning, favorites, backup/restore, station labels/metadata, and historical frequency ranking are implemented. These are historical/schedule tools, not propagation forecasts or guaranteed station identification.
- Smart Antenna Assistant: live receiver telemetry, five-reading batches, same-frequency/band/mode comparison, browser-local storage, batch-level summaries, and CSV export are implemented. Controlled antenna comparisons require device testing.
- Learning Mode: ten bilingual web lessons with browser-local quiz progress, six bilingual on-device reference cards, and a context-aware Signal Coach are implemented in source. Full-screen card and coach layouts still need physical LCD validation.
- Keyboard/localization: Persian/English keyboard, Wi-Fi AP picker, extended memory labels, contextual Persian shaping, constrained RTL rendering, translation catalog, and Arabic-script broadcast-text rendering are implemented in source. Font coverage and all screen layouts still require physical LCD validation.

The current target is the owner's ATS Mini V4 ESP32-S3-WROOM-1 N16R8 with SI4732 and 320 × 170 display. The firmware build workflow and native tests must pass for the exact `esp32s3-ospi` profile before an image is considered installable. Successful native tests do not replace firmware compilation or hardware testing. Do not publish a release or OTA image until build artifacts are verified and the device has passed the acceptance checklist.

## AMIR Smart Keyboard

Implemented a full-screen encoder-operated QWERTY keyboard (lowercase, uppercase, numbers/symbols, Persian character page, cursor navigation, space, backspace, clear, accept, cancel). Settings → Wi-Fi Manager scans visible 2.4 GHz access points, lists SSID/RSSI/channel/security, supports rescan and manual hidden-SSID entry, restores the prior Wi-Fi mode when cancelled, and preserves AP operation while scanning. SSID/password entry masks password text and stores credentials in the existing three-network list. Long-pressing an occupied Memory slot opens the extended station-label editor; up to 48 UTF-8 bytes are persisted separately from the legacy nine-byte record, with cleanup when a slot is erased or reassigned. UTF-8 helpers are isolated in KeyboardUtf8.h and have native unit tests.

Persian display support now includes a vendored GNU Unifont Arabic glyph subset with bundled license notices, contextual shaping for common Arabic/Persian letters (including Persian Peh, Tcheh, Jeh, Kaf and Gaf), Farsi Yeh normalization to the Yeh presentation forms supported by the bundled font, ZWNJ joining breaks, combining-mark preservation, strict UTF-8 validation, and a bounded RTL visual-order helper. Farsi Yeh is tested separately from Arabic Yeh. The visual-order helper is intentionally a constrained UI implementation, not a complete Unicode Bidirectional Algorithm implementation. A bilingual exact-key translation catalog now contains 195 entries and covers the main menu, settings and their common values, theme names, scanner operation labels and live DX quality prefixes, OTA/DSP status prompts, Wi-Fi picker and keyboard prompts, and About help text. Dynamic network labels translate fixed phrases while preserving SSIDs, host names, IP addresses, frequencies, and measured RSSI/SNR values. The RTL text-entry cursor uses the measured width of the shaped visual string. English remains available and is the fallback for unknown strings. The selected language is persisted in receiver settings.

The 88-pixel sidebar uses compact Persian wording. Band identifiers, mode/protocol abbreviations, numerical tuning steps, bandwidth figures, UTC offsets, RDS profile IDs, broadcast station names/text, firmware versions, URLs, and hardware diagnostic identifiers remain unchanged intentionally. A source audit of fixed status and message call sites is complete. Latest integrated receiver source baseline: `4c7bc3acb0bee8b92cac24ddf4cc9c1c10425754`. Existing Build Firmware run `52825687754` passed native unit tests and the OSPI, QSPI, and LilyGO T-Embed build profiles; the corresponding BOOT HUB CI run `52825687650` passed partition audit and ESP-IDF OSPI/QSPI/rollback profiles. Existing RADIO RESCUE Windows package run `52847830238` passed its portable x64 build and smoke tests on the recorded RADIO RESCUE tool-source commit `a20ccf46ea0e20abf0691b8d3d6236fca0118fa2`. These are CI results, not physical-device acceptance. Font glyph coverage verification and on-device LCD/RTL validation remain hardware acceptance items. The RTL helper is not a full Unicode bidi engine. ESP32-S3 Wi-Fi is 2.4 GHz only.


## AMIR Modern interface refresh

The default LCD palette is now AMIR Modern: deep navy background, high-contrast cool-white text, teal active controls, green signal accents and warm warning highlights. The modulation and VFO indicators are rendered as compact filled badges, and the active encoder-menu row has a slim accent rail. Existing display layouts and user-selectable themes remain available.

The embedded web interface now shares a self-contained responsive design system with dark surfaces, accessible focus states, mobile navigation, consistent forms and tables, reduced-motion handling, and compact receiver telemetry cards. The status dashboard surfaces frequency, band/mode, RSSI, SNR, battery and firmware at a glance. The memory editor retains its existing import/export/reorder/save behaviour and now follows the same visual system with horizontal overflow on narrow screens. No external fonts, stylesheets, scripts, icon packages or runtime network dependencies were added.

Validation is tracked separately from visual acceptance. Native tests, lint, and all three ESP32-S3 build profiles must pass on the final UI commit. Actual 320 × 170 LCD readability, Persian RTL placement, and browser layout on physical mobile/desktop devices still require manual acceptance; a successful CI build alone does not establish those visual results.
