# Smart Antenna Assistant

## Purpose

The Smart Antenna Assistant provides a live receiver snapshot and a controlled, browser-based way to compare antennas using the ATS Mini's own RSSI and SNR readings. It does not claim to measure calibrated field strength or automatically determine the best physical antenna position.

## Access and data flow

- Open the receiver web panel and choose **Antenna** (or visit `/antenna`).
- The authenticated `/antenna/live.json` endpoint reports the current frequency in Hz, band index, receive mode, RSSI, and SNR.
- The user explicitly captures each sample. The page does not silently build a test dataset.
- Captured samples are stored in that browser's local storage, not in receiver flash or LittleFS. Export CSV to keep a portable copy.
- The comparison groups samples only when frequency, band, and mode match exactly. It reports per-antenna sample count, mean RSSI, mean SNR, and observed SNR range.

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
6. Compare only rows with the same frequency, band, and mode. Five to ten samples per antenna are preferable.
7. Repeat the test at a second frequency if you want to understand band-dependent behavior.

For a wire antenna, also keep its route, height, orientation, and distance from indoor electrical noise sources consistent. Do not route an indoor wire where it can contact mains wiring, power equipment, or outdoor conductors.

## Interpretation and limitations

- RSSI and SNR are receiver-reported indicators, not calibrated dBm or laboratory-grade measurements.
- A higher average SNR is often a useful sign of cleaner reception on the same receiver and test conditions. RSSI alone does not establish intelligibility.
- Shortwave propagation and indoor noise can change during a test. Interleave antenna measurements (A, B, A, B) or repeat the test to reduce time-of-day bias.
- The assistant compares recorded readings; it cannot identify a station, predict propagation, or automatically find the best antenna placement.
- Samples remain in the browser that recorded them. Clearing site data may erase them; use CSV export for backup.

## Validation status

The web workflow and data handling are implemented in source. The live endpoint, browser behavior, authentication, and measurements still require compilation and testing on ATS Mini V4 hardware.
