# Intelligent Band Scanner design

## Purpose

Add a receiver-aware scanner that searches one selected AM/SW band for candidate signals and presents a short, reviewable list. It must not claim to identify stations from RSSI/SNR alone.

## Existing receiver behavior

- The current `Scan` menu item runs a local graph scan around the tuned frequency (200 samples) and returns to the original tuning state.
- `scanSweep()` already performs sequential SI4732 tuning and obtains native RSSI/SNR values. It is synchronous and its callback can stop the sweep by returning false.
- `scanBandRange()` can temporarily select a compatible AM/FM band and bandwidth, mute audio, sweep a range, then restore the previous band and frequency.
- These are useful primitives, but the new scanner must not run a long full-band sweep synchronously from the UI thread.

## Proposed scanner behavior

1. Start only on a supported AM/SW band selected by the user.
2. Scan a bounded range in small chunks, one frequency measurement at a time, yielding to the main loop between measurements.
3. Use a configurable minimum RSSI and minimum SNR gate, then apply hysteresis and neighbouring-sample prominence to reject isolated noise spikes.
4. Debounce candidates across adjacent samples and merge adjacent detections into one candidate centered on the strongest sample.
5. Pause at a candidate for user review; allow resume, skip, and save-to-memory actions.
6. Keep the existing current frequency, mode, band, bandwidth, BFO, mute state, and audio behavior recoverable on stop, cancellation, or error.
7. Keep a bounded in-RAM result list initially. Persistent reception history is a separate phase and must use batched writes.

## Initial conservative defaults

- Scope: current selected AM/SW band, never an implicit all-band sweep.
- Step: start at 10 kHz for a broad discovery pass; allow finer steps only after timing and receiver behavior are measured.
- Candidate gate: require both an RSSI floor and a minimum SNR, plus local prominence. Thresholds must be configurable and calibrated on real hardware rather than treated as universal signal-strength units.
- No automatic station name, language, or broadcast identification from signal metrics alone.

## State machine

`Idle -> Preparing -> Sampling -> CandidatePause -> Sampling -> Completed`

Any active state can transition to `Cancelling -> Restoring -> Idle`. Tune failure and invalid range must also enter the restoration path. The main loop owns progression; no unbounded wait or full-band blocking loop is permitted.

## User interaction and acceptance criteria

- A distinct `Smart Scan` entry must not replace or silently change the existing graph `Scan`.
- Display the current scan frequency and progress.
- Encoder/button actions must have documented meanings for pause/resume, skip, save, and cancel.
- The scanner must restore the original receiver state after normal completion and cancellation.
- A candidate can be saved through the existing memory API without overwriting an occupied slot.
- Validate on ATS Mini V4 / ESP32-S3 OSPI hardware with weak and strong reception, indoor noise, and cancellation at several points.

## Implementation order

1. Add scanner state and bounded candidate storage in a separate module.
2. Add a one-measurement-per-main-loop progression API and cancellation/restoration handling.
3. Add a dedicated menu entry and compact result/pause screen.
4. Add safe save-to-memory integration.
5. Build for the `esp32s3-ospi` profile and run hardware validation before publishing an installable OTA image.


## First implementation milestone

The current branch now contains an initial cooperative implementation with these deliberately limited capabilities:

- Scans only the currently selected AM shortwave band when its width is no more than 3 MHz. The broad `ALL` band, FM, and SSB are rejected.
- Uses 10 kHz steps and provisional receiver-metric gates: RSSI 12, SNR 3, and 2 dB prominence over both neighbours.
- Waits 120 ms after each confirmed tune before reading RSSI/SNR, reducing the chance of recording a transient measurement immediately after retuning.
- Keeps at most 12 candidates, merges detections within 20 kHz, and ranks candidates by a simple RSSI/SNR score.
- Advances from the main loop, so it does not hold the UI in a full-band blocking sweep. Encoder click pauses/resumes; a short press stops.
- Saves candidates as `DX01`, `DX02`, etc. into empty memory slots only. Existing memories are not overwritten.

These thresholds are starting points, not calibrated field-strength limits. The first milestone does not yet include editable thresholds, user-adjustable dwell controls, a dedicated candidate list, skip/navigation, reception-history timestamps, or automatic station identification. Build validation and testing on ATS Mini V4 OSPI hardware are required before treating this implementation as installable.
