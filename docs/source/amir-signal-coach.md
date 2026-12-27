# Signal Coach

## Purpose

The on-device Signal Coach gives concise, context-aware reception suggestions using the receiver's current mode, band type, RSSI and SNR values. It is opened from the main menu as **Signal Coach** and occupies the full 320x170 display.

## Advice rules

- SSB: suggests careful fine tuning and an appropriately narrow filter; reminds the listener to select USB or LSB correctly.
- FM: suggests a vertical telescopic antenna and reducing nearby switching-noise sources; recommends checking station audio rather than relying on RSSI alone.
- SW AM with SNR below 6: suggests trying a narrower bandwidth and moving a wire antenna away from indoor electronics.
- SW AM with RSSI below 18: suggests checking the antenna connection and trying a clearer position.
- Other SW AM conditions: suggests logging frequency, time and station identity, and repeating observations.
- Other modes/bands: shows general comparison guidance.

The screen also displays the current frequency, RSSI and SNR snapshot. The thresholds are simple guidance heuristics, not calibrated signal-quality limits. RSSI/SNR are receiver-reported indicators and can vary with mode, bandwidth, propagation and local interference.

## Safety and scope

The coach does not change frequency, mode, bandwidth, AGC, antenna, or other receiver settings. It does not identify a station or predict propagation. The user remains in control and should change one variable at a time when comparing reception.

## Validation

Source integration is complete on the amir-edition branch. Display fit, Persian glyph rendering and advice usefulness still require firmware compilation and testing on the target ATS Mini V4 hardware.
