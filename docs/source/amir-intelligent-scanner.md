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
5. Present a bounded candidate list after the sweep; allow encoder navigation, selective save-to-memory, and dismissal without saving.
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
- Defaults to a 10 kHz step, RSSI threshold 12, SNR threshold 3, 120 ms settling dwell, and a 0–100% window across the selected band. All six controls can be changed on the radio under Settings → Smart Scan Setup.
- Supports 5, 10, or 20 kHz scan steps; RSSI thresholds from 8 to 40; SNR thresholds from 1 to 20; settling dwell values of 120, 250, 400, or 600 ms; and independent start/end positions in 5% increments. The selected percentages are mapped to the active band and aligned to 1 kHz. A window narrower than one scan step is rejected safely.
- In Smart Scan Setup, rotate the encoder to adjust the displayed value, short-press to move through RSSI, SNR, step, dwell, start, and end, and long-press to save and return to Settings. The new range labels are localized for Persian and English. Values are retained in a dedicated preferences namespace and do not alter the main receiver settings schema.
- Waits for the selected settling dwell after each confirmed tune before reading RSSI/SNR, reducing the chance of recording a transient measurement immediately after retuning.
- Keeps at most 12 candidates, merges detections within at least 20 kHz (or twice the selected step, whichever is larger), and ranks candidates by a simple RSSI/SNR score.
- Advances from the main loop, so it does not hold the UI in a full-band blocking sweep. Encoder click pauses/resumes; a short press stops.
- Retains candidates in RAM for review after restoring the original tuned frequency and mute state. The user navigates the ranked list with the encoder and saves only the selected candidate with a short press. Each save uses the first empty memory slot; occupied memories are never overwritten. A long press closes review without saving remaining candidates.

These thresholds are starting points, not calibrated field-strength limits. The review list is bounded to 12 in-RAM candidates and shows frequency in kHz plus receiver-reported RSSI/SNR. Entering review tunes the receiver to the first candidate so it can be heard. Rotating the encoder tunes to the next or previous candidate using the normal confirmed-frequency path. During audition, the firmware samples live RSSI/SNR once per second and displays the latest reading plus the observed RSSI/SNR ranges and sample count. These ranges describe variation during the current audition; they are not a calibrated probability or a guarantee of station identity. A short press saves the highlighted candidate; after saving, the next candidate is previewed. A long press dismisses the remaining list and restores the frequency that was active before the scan. If no empty memory slot exists, the candidate remains available for review. Reception-history timestamps and automatic station identification are not yet implemented. Threshold, step, and dwell controls are configurable, but their default values still need calibration against real reception conditions. Build validation and testing on ATS Mini V4 OSPI hardware are required before treating this implementation as installable.


## Live progress display

While Smart Scan is tuning the selected band, the on-device sidebar reports the approximate completion percentage, the current scan frequency, and the number of completed measurements. The display also labels a paused scan. Progress is based on the selected start/end window and configured step; it is an operational indicator, not a time-to-completion estimate.


## Repeated-sweep waterfall

The local spectrum screen now retains up to 12 completed 200-point sweeps in PSRAM and renders them as a compact time history above the current RSSI/SNR trace. The newest row is at the bottom. Rows are drawn only when their start frequency and step match the latest sweep, so retuning to a different frequency window does not create a misleading frequency-aligned history. The display uses three simple receiver-RSSI buckets and is a visual comparison aid, not calibrated field strength or a continuous SDR waterfall. Repeated presses of the existing local Scan action at the same frequency window build the history. The buffer is volatile and is cleared by reboot; it is not part of the persistent reception-history database.
