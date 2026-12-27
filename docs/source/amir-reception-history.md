# AMIR EDITION Reception History

## First storage milestone

The firmware now observes the selected receiver state and records a reception entry after the same frequency, mode, and band remain selected for five seconds.

Each entry contains:
- UTC Unix timestamp, only when system time has been synchronized (timestamps before 2024 are rejected as unset).
- Frequency in Hz.
- Band index and demodulation mode.
- Receiver-reported RSSI and SNR.

## Storage and safety

- Records are stored in the existing LittleFS partition, separate from settings and memory slots.
- The history is a fixed ring of 128 records. New entries replace the oldest entries only after the ring is full.
- Up to four entries are buffered in RAM and written together; pending data is also flushed after one minute.
- A versioned header is checked on startup. Invalid or incompatible history files are recreated without formatting the entire filesystem.
- If the clock has not been synchronized, the current reception is skipped rather than saving a misleading timestamp.

## Current limitations

This milestone is the data-collection and persistence foundation only. It does not yet include a screen to browse entries, CSV/JSON export, user notes, station identification, or DX scoring. RSSI/SNR are receiver-reported indicators, not calibrated field-strength measurements. Validate persistence and flash behavior on ATS Mini V4 hardware before relying on the log for long-term use.
