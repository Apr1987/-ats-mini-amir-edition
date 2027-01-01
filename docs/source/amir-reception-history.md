# AMIR EDITION Reception History

## Collection and storage

The receiver records an observation after the same frequency, receive mode, and band remain selected for five seconds. Each record contains:

- UTC Unix timestamp, only when the receiver clock has been synchronized (timestamps before 2024 are rejected as unset).
- Frequency in Hz, band index, and receive mode.
- Receiver-reported RSSI and SNR.

The history uses a versioned LittleFS journal with a logical capacity of 128 records. Up to four new records are buffered in RAM and committed together. Pending records are also flushed after one minute. When the ring is full, the oldest record is replaced. The journal uses checksummed records and two alternating checksummed headers; the older valid header can be selected if the newest committed record set is damaged.

A legacy v1 history file is migrated into a separate v2 file. The legacy file is retained as a recovery copy after migration. An invalid or incompatible history file is handled without formatting the whole filesystem.

A mutex protects journal operations and snapshots because the receiver loop records observations while asynchronous web requests can export them. If UTC time is not valid, an observation is skipped rather than storing a misleading timestamp.

## Web history browser and exports

With the receiver web server enabled, open the authenticated `/history` page. The page provides a bilingual history browser with filtering and sorting, browser-local notes and favourites, and separate RSSI and SNR trend charts for up to the latest 64 observations.

The authenticated endpoints are:

- `/history.json`: a JSON snapshot of the stored reception records.
- `/history.csv`: a CSV export suitable for spreadsheet applications.

Exports contain up to the 128-record journal capacity in chronological order. The timestamp is a UTC Unix epoch value and frequency is in Hz; band and mode are stored as firmware indices. Notes and favourites are browser-local metadata and do not alter the receiver's flash journal. Notes can be included in the optional browser-generated CSV export.

## Interpretation and limitations

RSSI and SNR are receiver-reported indicators, not calibrated field-strength measurements. The history does not itself identify a station or prove that repeated observations came from the same transmitter. Use the audio and independent station/schedule information to confirm an identification.

The history journal has host coverage for its record/header codec, but that test does not exercise the complete LittleFS-backed writer, migration, interrupted-write recovery, or real flash endurance. Validate persistence, browser exports, recovery after interrupted writes, and flash-wear behaviour on ATS Mini V4 hardware before relying on the log for long-term use.
