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
- [ ] Add configurable range, step, and dwell controls plus a readable peak list.
- [ ] Validate scan cancellation and restoration of normal tuning/audio on hardware.

### Phase 2 - Intelligent Scanner
- [x] Add a cooperative SI4732 scanner that advances from the main loop without a full-band blocking sweep.
- [x] Add conservative RSSI/SNR gates, neighbouring-sample prominence, candidate merging, pause/resume, and stop.
- [x] Add a bounded candidate review list with encoder navigation and explicit save-to-empty-memory; dismissing review leaves unsaved candidates out of persistent memory.
- [x] Make resume retune the active scan point before taking a measurement, avoiding stale tune results after a pause.
- [x] Add a short signal-settling interval after each confirmed tune before RSSI/SNR sampling.
- [ ] Add user-configurable thresholds, dwell controls, and direct candidate audition.
- [x] Inspect the existing graph scan and band-range sweep APIs; document the scanner state machine and hardware acceptance criteria in `docs/source/amir-intelligent-scanner.md`.

### Phase 3 - Reception History
- [x] Add a versioned, bounded 128-entry LittleFS ring with UTC timestamp, frequency, band, mode, RSSI, and SNR.
- [x] Collect only after a stable five-second tune; buffer up to four entries and flush periodically.
- [x] Add an authenticated bilingual web history browser.
- [x] Add authenticated JSON and CSV export endpoints.
- [x] Add browser-local notes to displayed history records and include them in an optional CSV export; receiver flash schema remains unchanged.\n- [ ] Validate persistence/flash behavior on hardware.

### Phase 4 - DX and Learning
- [x] Add an authenticated Smart Antenna Assistant with live receiver telemetry, five-reading user-started batches sampled at 1.5-second intervals, same-frequency/band/mode comparisons, browser-local test storage, variation ranges, batch-level comparison, cautious provisional SNR verdicts, and CSV export.\n- [ ] Validate the live endpoint and controlled antenna comparison workflow on ATS Mini V4 hardware.
- [x] Add a bilingual interactive web learning page with six practical lessons and knowledge checks.
- [ ] Add on-device learning cards and context-aware receiver tips.
- [x] Add an initial DX discovery dashboard based on measured reception history, including strongest SNR/RSSI observations and repeat-frequency summaries.
- [x] Correlate reception observations with trusted broadcast schedules; keep propagation references clearly separate from measured reception data.
- Separate measured facts from estimates and reference schedules.

## Current status

Phase 1 has begun. The first source change adds local RSSI peak detection and visual markers to the existing stepped scan graph. The code is committed on `amir-edition`; compilation and hardware behavior are not yet validated. This is a stepped receiver scan, not a simultaneous wideband SDR spectrum analyzer. Phase 2 now has an initial cooperative Smart Scan implementation on `amir-edition`. It adds a separate main-menu item, scans only a selected narrow AM shortwave band, pauses/resumes or stops through the encoder, and retains up to 12 promising candidates for review after restoring the original receiver frequency and mute state. The user navigates the list with the encoder, audibly previews each candidate through a confirmed tune, sees one-second live RSSI/SNR readings and observed metric ranges, and explicitly saves one candidate at a time to an empty memory slot; closing review restores the pre-scan frequency and does not save remaining candidates. Resume retunes the active point before sampling, and each confirmed tune is followed by a 120 ms settling interval before RSSI/SNR is recorded. Build validation and hardware testing are still pending. The scanner uses fixed provisional thresholds (RSSI 12, SNR 3, and 2 dB local prominence), scans a selected AM SW band up to 3 MHz wide in 10 kHz steps, and shows frequency plus receiver-reported RSSI/SNR. Editable thresholds, dwell controls, and longer-term rolling stability history remain future work. Phase 3 now includes a bounded persistent reception log, an authenticated bilingual web browser, and JSON/CSV exports. User notes and hardware validation remain outstanding. Phase 4 has started with an authenticated bilingual web learning guide covering bands, modes, RSSI/SNR, bandwidth, antennas, and weak-signal troubleshooting; on-device lessons remain future work. Schedule-aware DX correlation now includes active EiBi listings and historical AM SNR ranking, with direct AM tuning from the web schedule.

The Smart Antenna Assistant is now present in the authenticated web panel at `/antenna`. It reads live frequency, band, mode, RSSI, and SNR from the receiver; the user explicitly captures samples under named antenna profiles. Comparisons are grouped only for matching frequency, band, and mode, and report mean RSSI/SNR and observed SNR range. Test records are stored in the browser's local storage and can be exported as CSV; they are not written to receiver flash. The initial profiles are telescopic, passive donut, and 5 m wire, with a custom label option. Compilation, live endpoint behavior, and hardware measurements remain unvalidated.

Antenna test capture now groups five one-second receiver snapshots into one batch and discards the batch if frequency, band, or mode changes during capture. The comparison table includes observed RSSI and SNR ranges, and CSV export prefixes spreadsheet-formula-like text. These safeguards improve repeatability but do not replace controlled A/B testing or hardware validation.

The antenna sampling cadence is approximately 1.5 seconds, aligned with the firmware's approximately 1.2-second RSSI/SNR display refresh cadence to reduce repeated reads of the same displayed sample. This is still a receiver-reported metric workflow and needs on-device timing validation.

Antenna comparison now evaluates the mean of each five-reading capture batch as the comparison unit. New batches have identifiers carried into CSV exports. A provisional SNR advantage is displayed only with at least three batches per leading antenna, a mean difference of at least two receiver-reported units, and non-overlapping observed batch-mean ranges. This is explicitly a heuristic, not a formal significance test. Legacy records without batch IDs are grouped conservatively as one batch.

DX Discovery enhancement: repeated receptions are now grouped by exact frequency, band, and mode; the dashboard includes median/max SNR, mean RSSI, and distinct UTC observation dates from valid history records. This is reception-history analysis only, not station identification or a propagation forecast.

DX Time Intelligence enhancement: the dashboard groups valid history by exact frequency, band, mode, and browser-local hour. It displays only hour windows with at least three observations across at least two local dates, reporting median SNR and sample/date coverage. The browser time zone is explicit; this is retrospective analysis, not a propagation forecast.

Smart DX Scheduler enhancement: the authenticated web panel now exposes active EiBi shortwave broadcast schedule entries in UTC (2.3–30 MHz), including concurrent entries on shared frequencies. The dashboard annotates exact-frequency AM history with median SNR and sample count. Requires synchronized receiver time and a locally downloaded EiBi schedule; no automatic tuning or propagation prediction is implied.


Smart DX Scheduler interaction: active schedule rows now include a direct AM tune action. The authenticated web endpoint validates and queues one frequency request; the receiver main loop selects a matching AM shortwave band and tunes the SI4732. Requests are bounded to 2.3–30 MHz and concurrent queued requests are rejected. This is a tuning convenience, not station identification or a reception guarantee. Build and hardware validation remain pending.


Reception History now supports short browser-local annotations keyed to each exact record. An optional CSV export combines the receiver's history snapshot with matching notes. Notes intentionally remain in the browser and do not consume receiver flash or change the versioned LittleFS ring format. Hardware and browser validation remain pending.


Reception History web UI now includes client-side frequency search (Hz/kHz/MHz), modulation filter, minimum-SNR threshold, and sorting by recency, SNR, or frequency. Filtering affects only the displayed snapshot and never mutates the receiver's stored records. Hardware/browser validation remains pending.


Reception History favorites: added browser-local star markers for exact reception records, a favorites-only filter, and a `favorite` field in the annotated CSV export. Favorites remain separate from receiver flash and do not protect records from the bounded history ring; browser storage is capped at 128 favorite keys. Build and browser/hardware validation remain pending.


DX Favorites: added an independent browser-local list of up to 100 shortwave frequencies/station labels. Entries can be added manually or starred from active EiBi rows, removed individually, and quickly tuned through the existing queued AM shortwave tune endpoint (2300–30000 kHz). Favorites do not modify receiver history or flash. Build and browser/hardware validation remain pending.


DX Favorites backup/restore: added versioned JSON export and validated merge-import. Import validates the full file before mutation, enforces 64 KiB/100-entry limits and frequency/name/source constraints, deduplicates entries, and retains the old list if validation, capacity, or browser storage fails. No receiver flash/API changes. Build and browser/hardware validation remain pending.


DX Station Manager: favorite records now carry optional country, language, and notes; grouped station overview combines normalized labels and lists saved frequencies; shared-frequency count is shown. JSON backup version 2 preserves metadata and importer remains backward-compatible with version 1. Grouping is label-based, not automatic station identification. Browser-only storage; hardware validation pending.


DX favorite frequency intelligence: the dashboard now calculates median SNR and sample count from valid AM reception-history records for each exact favorite kHz frequency. Station groups identify the highest observed median among that station label's saved frequencies. Historical indicator only; no prediction or automatic station identification. Build and device validation pending.

DX Station Manager search: live filtering by station label, country, language, note, and frequency; group overview continues to summarize the full list.

DX Favorites storage safety: add/edit/remove operations now roll back their in-memory mutation if local-storage persistence fails; import already preserves the previous list on failure.

Best-frequency ranking now requires at least three matching AM history samples per candidate frequency; smaller sample sets remain visible as raw historical indicators but are not used to crown a winner.


Radio Learning Mode expanded from six to ten bilingual interactive lessons, adding SSB fine tuning, UTC/DX schedule interpretation, memory/history and station-identification evidence, and local noise isolation. Correct quiz answers mark lessons complete; progress is stored browser-locally and reflected in navigation/counter. No automatic receiver control. Browser validation and hardware review pending.


## AMIR Smart Keyboard

Implemented a full-screen encoder-operated QWERTY keyboard (lowercase, uppercase, numbers/symbols, Persian character page, cursor navigation, space, backspace, clear, accept, cancel). Settings → Wi-Fi Manager scans visible 2.4 GHz access points, lists SSID/RSSI/channel/security, supports rescan and manual hidden-SSID entry, restores the prior Wi-Fi mode when cancelled, and preserves AP operation while scanning. SSID/password entry masks password text and stores credentials in the existing three-network list. Long-pressing an occupied Memory slot opens the extended station-label editor; up to 48 UTF-8 bytes are persisted separately from the legacy nine-byte record, with cleanup when a slot is erased or reassigned. UTF-8 helpers are isolated in KeyboardUtf8.h and have native unit tests.

Persian display support now includes a vendored GNU Unifont Arabic glyph subset with bundled license notices, contextual shaping for common Arabic/Persian letters (including Persian Peh, Tcheh, Jeh, Kaf, Gaf, and distinct Farsi Yeh presentation forms), ZWNJ joining breaks, combining-mark preservation, strict UTF-8 validation, and a bounded RTL visual-order helper. Farsi Yeh is tested separately from Arabic Yeh. The visual-order helper is intentionally a constrained UI implementation, not a complete Unicode Bidirectional Algorithm implementation. A bilingual exact-key translation catalog now contains 195 entries and covers the main menu, settings and their common values, theme names, scanner operation labels and live DX quality prefixes, OTA/DSP status prompts, Wi-Fi picker and keyboard prompts, and About help text. Dynamic network labels translate fixed phrases while preserving SSIDs, host names, IP addresses, frequencies, and measured RSSI/SNR values. The RTL text-entry cursor uses the measured width of the shaped visual string. English remains available and is the fallback for unknown strings. The selected language is persisted in receiver settings.

The 88-pixel sidebar uses compact Persian wording. Band identifiers, mode/protocol abbreviations, numerical tuning steps, bandwidth figures, UTC offsets, RDS profile IDs, broadcast station names/text, firmware versions, URLs, and hardware diagnostic identifiers remain unchanged intentionally. A source audit of fixed status and message call sites is complete. Firmware CI build and unit-test jobs are currently queued; font glyph coverage verification and on-device LCD/RTL validation remain pending. The RTL helper is not a full Unicode bidi engine. ESP32-S3 Wi-Fi is 2.4 GHz only.
