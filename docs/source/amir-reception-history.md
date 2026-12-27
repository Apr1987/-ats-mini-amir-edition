# AMIR EDITION Reception History

## Collection and storage

The firmware observes the selected receiver state and records a reception entry after the same frequency, mode, and band remain selected for five seconds.

Each entry contains:
- UTC Unix timestamp, only when system time has been synchronized (timestamps before 2024 are rejected as unset).
- Frequency in Hz.
- Band index and demodulation mode.
- Receiver-reported RSSI and SNR.

The history is stored as a versioned, fixed ring of 128 records in LittleFS. Up to four entries are buffered in RAM and written together; pending data is also flushed after one minute. New entries replace the oldest entries only after the ring is full. Invalid or incompatible history files are recreated without formatting the entire filesystem.

A mutex protects history storage and snapshots because the main radio loop writes records while asynchronous web requests may export them. If the clock has not been synchronized, entries are skipped rather than saving misleading timestamps. Clock validity is checked at most once per second after the five-second stable-tune threshold.

## Web export

When the radio's web server is enabled, open the authenticated `/history` page to browse the latest records in a bilingual table. The page provides refresh, CSV download, and JSON download actions.

The following authenticated endpoints back the page and can also be opened directly:
- `/history.json`: JSON snapshot containing the record count and reception records.
- `/history.csv`: downloadable CSV snapshot suitable for spreadsheets.

Both endpoints use the existing web login credentials. The export contains the newest records in chronological order, up to the 128-entry capacity. The CSV timestamp is a UTC Unix epoch value; frequency is in Hz. Band and mode are stored as firmware indices.

## Radio Learning Mode

The authenticated `/learn` web page provides six bilingual lessons with short knowledge checks: band selection, AM/FM/SSB modes, RSSI/SNR, bandwidth, antenna placement, and weak-signal troubleshooting. The page is self-contained and works from a phone browser. The lessons are practical guidance, not automatic receiver control or a substitute for checking local propagation and station schedules.

## Current limitations and validation

This is a storage and export milestone, not yet a complete history user experience. It does not include an on-device browser, human-readable station identification, user notes, or DX scoring. RSSI/SNR are receiver-reported indicators, not calibrated field-strength measurements. Validate persistence, web export, and flash behavior on ATS Mini V4 hardware before relying on the log for long-term use.
