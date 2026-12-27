# Smart Antenna Assistant

## Purpose

The Smart Antenna Assistant provides a live receiver snapshot and a controlled, browser-based way to compare antennas using the ATS Mini's own RSSI and SNR readings. It does not claim to measure calibrated field strength or automatically determine the best physical antenna position.

## Access and data flow

- Open the receiver web panel and choose **Antenna** (or visit `/antenna`).
- The authenticated `/antenna/live.json` endpoint reports the current frequency in Hz, band index, receive mode, RSSI, and SNR.
- The user explicitly starts each test batch. A batch captures five readings about 1.5 seconds apart and is committed only if frequency, band, and mode remain unchanged for the entire batch. The page does not silently build a test dataset.
- Captured samples are stored in that browser's local storage, not in receiver flash or LittleFS. Export CSV to keep a portable copy.
- The comparison groups samples only when frequency, band, and mode match exactly. It reports per-antenna sample count, mean RSSI, observed RSSI range, mean SNR, and observed SNR range.

## Initial antenna profiles

The page starts with three profiles relevant to common ATS Mini experiments:

- Telescopic antenna
- Passive donut antenna
- 5 m wire antenna

A custom label is also available. The profile name is only a label; the firmware cannot detect which antenna is physically connected.

## Recommended controlled test

1. Choose one fixed frequency in a band and select one receive mode.
2. Keep the receiver in the same location and orientation throughout the comparison.
3. Keep bandwidth, AGC/attenuation, volume, and other receiver settings unchanged.
4. Connect one antenna, wait for the reading to settle, and capture at least three samples.
5. Repeat for the other antennas as close together in time as practical.
6. Compare only rows with the same frequency, band, and mode. Run two or three batches per antenna. Alternate antennas (A, B, A, B) rather than completing all tests for one antenna first, so changing propagation is less likely to bias the result.
7. Repeat the test at a second frequency if you want to understand band-dependent behavior.

For a wire antenna, also keep its route, height, orientation, and distance from indoor electrical noise sources consistent. Do not route an indoor wire where it can contact mains wiring, power equipment, or outdoor conductors.

## Interpretation and limitations

- RSSI and SNR are receiver-reported indicators, not calibrated dBm or laboratory-grade measurements.
- A higher average SNR is often a useful sign of cleaner reception on the same receiver and test conditions. RSSI alone does not establish intelligibility.
- Shortwave propagation and indoor noise can change during a test. Interleave antenna measurements (A, B, A, B) or repeat the test to reduce time-of-day bias.
- The assistant compares recorded readings; it cannot identify a station, predict propagation, or automatically find the best antenna placement.
- CSV export prefixes spreadsheet-formula-like user text to reduce the risk of CSV formula injection. Samples remain in the browser that recorded them. Clearing site data may erase them; use CSV export for backup.

## Validation status

The web workflow and data handling are implemented in source. The live endpoint, browser behavior, authentication, and measurements still require compilation and testing on ATS Mini V4 hardware.

## Batch capture behavior

Each button press captures five receiver snapshots at approximately 1.5-second intervals. If frequency, band, or mode changes during capture, the entire batch is discarded. This prevents a mixed-condition batch from being included in the comparison. RSSI and SNR ranges expose variation during the batch; they are descriptive observations, not calibrated uncertainty bounds.

The receiver's main loop refreshes the displayed RSSI/SNR globals on an approximately 1.2-second cadence. The batch interval is therefore set to 1.5 seconds to reduce duplicate reads of the same displayed sample; actual timing remains subject to loop scheduling.

## Batch-level comparison and result assessment

- Every new five-reading capture batch receives a shared batch identifier, which is included in CSV export.
- The comparison first averages the five readings inside each batch. It then compares the batch means for each antenna, so five readings from one capture are not incorrectly treated as five independent experiments.
- The table reports the number of batches and the mean/range of batch-level RSSI and SNR.
- A provisional SNR advantage is shown only when both of the top two antennas have at least three recorded batches, the mean SNR difference is at least 2 receiver-reported units, and their observed batch-mean SNR ranges do not overlap.
- Otherwise the page says that the evidence is insufficient or inconclusive. This is a conservative heuristic, not a formal statistical significance test or calibrated uncertainty estimate.
- Older saved samples without batch identifiers are grouped together as one legacy batch per antenna/frequency/band/mode, preventing each old reading from being misrepresented as an independent test.
- Interleave antennas (A, B, A, B) and repeat on more than one occasion. Propagation and local noise can change while testing.

## DX history intelligence

The DX page groups repeated observations by the exact frequency, band, and reception mode rather than frequency alone. For repeated groups it reports the number of records, median and maximum receiver-reported SNR, mean RSSI, and the number of distinct UTC dates represented in the history.

The median SNR reduces the influence of a single unusually high or low reading. Multiple UTC dates indicate that a signal was observed in more than one calendar day, but do not prove long-distance reception, identify a station, or predict propagation. The page uses only valid timestamped history records and keeps the raw best-SNR and best-RSSI observations visibly separate.

These values are comparative indicators from the receiver, not calibrated field-strength measurements or formal propagation forecasts. Confirm a DX reception by listening for station identification and checking independent broadcast information.

## DX time-window analysis

The DX dashboard also groups observations by exact frequency, band, and mode, then bins them by the browser's local clock hour. A time window is shown only when that hour has at least three valid observations across at least two distinct local calendar dates. The table reports the observation count, median receiver-reported SNR, and number of represented dates; rows are sorted by median SNR.

The browser time zone is displayed explicitly. This is a retrospective summary of the timestamps already stored in receiver history, not a propagation forecast or proof that a station will be available at that hour. Sparse history produces no recommendation rather than a guessed best time. Clock correctness and time-zone configuration affect the result.

## Smart DX Scheduler

The DX dashboard exposes the receiver's currently active EiBi shortwave broadcast schedule through an authenticated JSON endpoint. It requires a valid receiver clock and a schedule file already downloaded to LittleFS. EiBi transmission times are evaluated in UTC, matching the receiver's UTC clock; the dashboard labels schedule end times as UTC.

The endpoint returns up to 40 active entries in the 2.3–30 MHz shortwave broadcast range and retains multiple currently active station entries that share a frequency. The dashboard cross-references exact kHz frequency against AM-mode history only, then shows the median historical SNR and sample count when observations exist. Entries with no matching history remain visible rather than being hidden.

This is a schedule-aware tuning aid, not a propagation forecast or a guarantee of reception. Schedule data may be stale, clock synchronization may be absent, and the EiBi listing can contain schedule errors or omit broadcasters. The endpoint does not automatically retune the receiver.


## Selecting a scheduled station

Each active EiBi row now has a **Tune** action. The browser sends the requested frequency to the authenticated `POST /dx/tune` endpoint. The web task validates the numeric shortwave range and queues one request; it does not access the SI4732 directly. The main radio loop then selects the narrowest matching AM shortwave band, switches to AM if needed, and tunes the receiver. A second request is rejected while one is already queued.

The action changes the receiver's current band/mode/frequency. It does not claim that the scheduled broadcast is audible, and it does not verify station identity. The endpoint accepts only 2.3–30 MHz and always tunes in AM; SSB services are not inferred from the EiBi row. Build and on-device validation are still required.


## Browser-local reception notes

The reception-history table allows a short note (up to 120 characters) to be attached to each displayed record. Notes are keyed by the record's UTC timestamp, frequency, band, and mode, and are stored in the current browser's local storage only. They are not written to LittleFS and do not alter the receiver's history ring. Use **CSV همراه یادداشت‌ها** to export the visible receiver records with their matching notes; the separate raw CSV and JSON endpoints remain unchanged. Browser storage can be cleared independently of receiver history, so export a copy when notes matter.


## Reception-history filters

The history page filters its currently returned records in the browser without changing or deleting receiver data. Frequency search accepts Hz, kHz, or MHz text; mode can be restricted to FM, LSB, USB, or AM; a minimum SNR threshold can be applied; and rows can be sorted by newest timestamp, highest SNR, or ascending frequency. The status line reports the visible count against the full returned history count. These controls operate on the bounded history snapshot (up to 128 records), not on an unbounded archive.


## Browser-local DX favorites

The Reception History table can mark an individual record as a favorite. Favorites are keyed by the exact record timestamp, frequency, band, and mode, and are stored only in the current browser's local storage. The favorites-only filter narrows the current history snapshot; it does not pin records in receiver flash or prevent the radio's bounded history ring from rolling over. The annotated CSV export includes a `favorite` column (`yes`/`no`) alongside notes. Browser storage is limited to 128 favorite keys; removing a star frees a slot. Favorites are not synchronized between browsers or devices.


## DX Favorites

The DX dashboard has a browser-local favorites list independent of the receiver's rolling reception history and the currently active EiBi schedule. Users can add a shortwave frequency manually (2300–30000 kHz) with an optional label, or star an active EiBi schedule row. Each saved item can be tuned through the existing authenticated `POST /dx/tune` queue, which tunes AM only; it reports that a request was queued, not that a station is audible. Favorites are stored in the current browser's local storage, capped at 100 entries, and can be removed individually. They are not written to LittleFS and are not synchronized across browsers/devices.


## DX Favorites backup and restore

The DX Favorites section exports a versioned JSON backup (`amir-edition-dx-favorites.json`) and imports the same format. Export version 2 includes frequency, label, source, country, language, and notes; import remains backward-compatible with version 1. Import validates the format/version and every record before changing the current list, rejects files over 64 KiB or with more than 100 entries, validates integer shortwave frequency (2300–30000 kHz), name length (64 characters), country (48), language (32), notes (180), and source (`EiBi` or `Manual`), then merges without duplicates. Import never overwrites existing favorites. If the merged list would exceed 100 items or browser storage fails, the previous list is retained. The backup contains favorite metadata only, not receiver history or credentials.

## DX Station Manager

Each favorite supports optional country, language, and a short free-form note, editable inline and saved in browser local storage. A grouped overview combines favorites with the same normalized station label and lists their saved frequencies, country, and language. The dashboard also reports frequencies shared by multiple favorite entries. This grouping is a user-maintained label-based aid, not automatic broadcaster identification; identical labels can refer to different services, and one broadcaster may use different labels. Metadata fields are bounded to 48 characters for country, 32 for language, and 180 for notes. JSON version 2 preserves these fields; version 1 backups remain importable.


### Historical best-frequency hint

For each saved favorite, the DX dashboard can show the median SNR of valid AM-mode reception-history records at the same integer kHz frequency. The station-group overview ranks a favorite station's saved frequencies by that observed median only when each candidate has at least three valid AM history samples, and shows the winning frequency when sufficient history exists. This is a retrospective comparison of receiver-reported samples only: it is not calibrated signal strength, proof of station identity, or a propagation forecast. Results appear after the history data loads; frequencies without matching AM history show no data.

The DX Station Manager also includes a live text filter across station label, country, language, note, and frequency. The grouped overview remains based on the full favorites list while the detailed table is filtered.

Favorite edits, removals, and additions now roll back in-memory changes if browser local-storage persistence fails, keeping the visible list consistent with the saved data.
