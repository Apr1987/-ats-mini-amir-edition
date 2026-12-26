# AMIR EDITION

An experimental, bilingual (Persian/English) enhancement track for ATS Mini.

## Baseline

- Upstream project: https://github.com/esp32-si4732/ats-mini
- Baseline branch: the fork's `main` branch, verified to report firmware version 2.51 (`VER_APP 251`).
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
- Inspect the SI4732 measurement APIs and existing scan implementation.
- Implement a bounded stepped sweep with configurable range, step, dwell time, and cancellation.
- Render a compact graph and peak list.
- Validate that normal tuning/audio is restored after leaving the view.

### Phase 2 - Intelligent Scanner
- Reuse the sweep engine.
- Add threshold, squelch/hysteresis, pause/resume, skip list, and memory-save action.

### Phase 3 - Reception History
- Define a versioned, bounded record format and export/import strategy.
- Add storage failure handling and flash-wear safeguards.

### Phase 4 - DX and Learning
- Add bilingual explanatory content.
- Separate measured facts from estimates and reference schedules.

## Current status

Repository scaffold only. No firmware source files have been modified yet, and no binary has been built or validated.
