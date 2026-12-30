# AMIR EDITION UI modernization

## Design direction

The receiver display and web interface use an AMIR visual language: deep navy surfaces,
high-contrast text, teal primary accents, green signal-quality accents and warm warning
colors. The design is intentionally self-contained and does not download fonts, scripts,
icons or stylesheets at runtime.

## Device display

- The default theme is now **AMIR Modern**, using a dark navy and teal palette.
- Band, modulation and VFO indicators use compact filled badges.
- The active encoder-menu row has a narrow accent rail for clearer focus.
- Existing display layouts, receiver controls, language selection and theme editor remain
  available. The changes do not add background animation or recurring work to the receiver
  control loop.

## Web interface

The shared web page shell provides responsive navigation, consistent tables and form
controls, accessible focus indicators, compact telemetry cards and reduced-motion support.
The receiver status page highlights frequency, band/mode, RSSI, SNR, battery and firmware.
The memory manager uses the same palette and retains its import, export, reorder and save
behaviour.

No external CSS, JavaScript, web fonts or image dependencies are introduced. This keeps
the interface available without internet access and avoids additional network, heap and
flash costs associated with third-party assets.

## Workflow improvements

- Added a browser-local Quick Access dashboard. Users can pin and unpin the radio,
  memory, antenna assistant, history, DX, learning, configuration and Wi-Fi pages.
  Pinned shortcuts are stored locally in the browser and do not consume receiver flash.
- Added named antenna profiles to the Smart Antenna Assistant. Profiles preserve the
  antenna label and can be loaded, replaced or deleted; measurement batches remain
  separate and are not silently mixed or rewritten.
- Added configurable live Signal Watch thresholds. A visual alert appears when both
  receiver RSSI and SNR meet the user's configured thresholds. It is local to the page
  and does not retune or change receiver settings.
- Added independent RSSI and SNR trend charts to Reception History, plotting up to the
  latest 64 recorded observations with separate scales to avoid conflating the metrics.

These additions use browser-local storage and native browser APIs only. They introduce
no third-party scripts, fonts, icons, services or background network dependencies.

## Validation

The changes must pass the repository unit tests, lint workflow and firmware builds for
ESP32-S3 QSPI, OSPI and LilyGO T-Embed profiles. Visual acceptance on the physical
320x170 display and browser checks on mobile/desktop remain hardware/manual validation
items and cannot be inferred from a successful compile.


## Browser-local user profiles

The `/profiles` page provides up to eight named browser-local profiles. Each profile snapshots and restores only the AMIR EDITION web preferences stored under these keys:

- `amirEdition.antennaProfiles.v1`
- `amirEdition.signalWatch.v1`
- `amirEdition.quickAccess.v1`

Profiles can be created from the current browser state, activated, refreshed from the current state, or deleted. They are isolated per browser storage and do not modify receiver hardware settings, device login credentials, firmware configuration, or data on another browser. Clearing browser storage removes these profiles. No server-side account system is implied.

## DX identification and watchlist scope

The firmware already has live FM RDS station identification, shortwave EiBi schedule matching, named-frequency labels, and saved DX favorites/history. These capabilities are reused rather than duplicated as a second station database or a parallel watchlist. Shortwave identification is schedule-based and depends on a valid device clock and available EiBi data; it is not guaranteed for every reception.
