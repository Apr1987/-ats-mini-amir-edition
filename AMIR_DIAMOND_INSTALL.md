# AMIR EDITION: Diamond Dual Boot installation profile

**Status:** All repository CI checks for the current AMIR EDITION head passed; OSPI app-only package audited. Device-side partition reconciliation and on-device acceptance remain pending.  
**Target:** ATS Mini V4, ESP32-S3 N16R8, Diamond Dual Boot v2.4, 16 MiB flash (device state still requires fresh verification).  
**Build profile:** OSPI + `FlashSize=16M` + `AMIR_PERSIAN_TEXT_LOW_STACK` + `AMIR_DIAMOND_SAFE_SLOT`.

## Safety objective

Install AMIR EDITION as an ordinary application image into one Diamond application slot. Do not replace the Diamond boot manager, bootloader, partition table, or the other application slot.

The Diamond profile is deliberately conservative because Diamond's 16 MiB layout shares LittleFS between slots and maps the `settings` partition separately for each slot.

## Reference Diamond 16 MiB layout

The public Diamond ATS Mini documentation and project references describe the following expected layout. These offsets are reference values only and have **not** been verified against the receiver's currently installed Diamond Dual Boot v2.4 partition table:

- App 0 / Slot A: `0x010000`
- App 1 / Slot B: `0x390000`
- Maximum application image: `3,670,016` bytes for the 16 MiB model.
- Shared LittleFS partition: `0xA00000`.
- Slot-specific `settings` NVS partitions are selected through the active partition table.

References:
- https://diamondradio.web.app/atsmini.html
- https://github.com/khanfar/diamond-radio-ats-mini

The only currently available full-flash backup in the project files is a 16 MiB dump whose partition table is the ordinary 8 MiB ATS Mini layout (`app0` at `0x10000`, `app1` at `0x310000`, LittleFS at `0x610000`, ending at `0x800000`), with the upper 8 MiB erased. Its capture state relative to the Diamond installation is not established, so it is **not evidence of the active Diamond partition map**. The repository's ordinary `ats-mini/partitions.csv` is also an 8 MiB receiver layout and must never be flashed as part of this slot installation. Reconcile the active table from a fresh full backup of the current Diamond installation before writing.

## Diamond-safe compile-time behavior

When `AMIR_DIAMOND_SAFE_SLOT` is enabled:

1. Built-in ATS Mini OTA upload and network-update entry points reject updates. Use the Diamond manager's slot-aware installer/update path instead. The ordinary ATS Mini updater can target the opposite slot.
2. Holding the encoder during startup does not invoke the factory-preferences reset path, and a stuck button cannot block startup waiting for release.
3. `prefsInvalidate()` and `nvsErase()` do not erase settings.
4. `diskInit()` ignores the legacy storage-version marker in safe mode and attempts to mount shared LittleFS directly. It never formats the volume or writes the legacy version marker; if mounting fails, it returns without formatting. This keeps AMIR's isolated files available on a fresh slot without risking the shared volume.
5. AMIR's splash image uses `/amir-splash.png`, avoiding the shared Diamond boot-image path.
6. AMIR reception-history files retain their dedicated `/amir-history-*` names.

The normal OSPI/QSPI/LilyGO profiles are not all converted to Diamond-safe mode. The Diamond-safe define is applied to the OSPI build target only.

## Current CI and OSPI artifact

Current head: `c7d7c7c5bf0d0942207f0f6c30e4867dd5ccbb25`  
Workflow run: [Build Firmware #817](https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53054600434)

- Native unit tests: passed.
- OSPI firmware build: passed.
- QSPI firmware build: passed.
- LilyGO T-Embed firmware build: passed.
- Workflow conclusion: success. The release job was skipped; no GitHub release is claimed.

Current OSPI OTA artifact:
- Name: `ats-mini-v2.51-1046-gc7d7c7c5-ospi-ota.bin`
- Application image size: `1,993,328` bytes.
- Application image SHA-256: `875cc49e69b2294f2e0be94b60648d02b1ee32c6405e2cb3362493611c338bcd`
- App-only package: `AMIR-EDITION-Diamond-Slot-App-OSPI-v2.51-1046-gc7d7c7c5.zip`
- ZIP size: `1,272,375` bytes.
- ZIP SHA-256: `ce4c5df7301b0feccc6f890fb3fadba66d1077b6334c66474d9237c5e3cd50fd`.
- The package contains only `ats-mini.ino.bin`; its extracted binary hash matches the OTA artifact hash. It contains no bootloader or partition table.
- The application image is below the published `3,670,016`-byte 16 MiB Diamond slot limit.

## Installation package rules

After the remaining device-side gates are satisfied:

- Use only the verified OSPI application-only package/raw application `.bin` for Diamond's **Install firmware into Slot A/B** action.
- Do not flash the generated bootloader, partition-table, `boot_app0`, or merged image.
- Do not use Clean Install, Full Restore, or any action that replaces the boot manager.
- Keep the known-good firmware in the other slot.
- Recheck the application image SHA-256 before installation.
- Do not use AMIR's built-in OTA. Future updates must be performed through Diamond's slot-aware installer for the same selected slot.

## Remaining acceptance gates

- [x] Complete the OSPI firmware build with the Diamond-safe define (`FlashSize=16M`).
- [x] Complete QSPI firmware build (repository-wide check; Diamond-safe define remains OSPI-only).
- [x] Complete LilyGO CI build (repository-wide check; Diamond-safe define remains OSPI-only).
- [x] Complete native unit tests, including normal and low-stack Persian text paths.
- [x] Verify current-head OSPI application artifact and app-only package integrity.
- [ ] Reconcile the actual on-device partition table from a fresh full-flash backup of the current Diamond installation.
- [ ] Confirm the installed Diamond version and the empty destination slot.
- [ ] Install only after the above checks pass.
- [ ] Perform first boot and functional tests when the radio is available, including Persian Yeh (`ی`), mixed Persian/Latin text, keyboard, RDS/station names, clipping, reception history, and splash image.

No flash, bootloader, partition-table, eFuse or hardware write is authorized by this profile document.
