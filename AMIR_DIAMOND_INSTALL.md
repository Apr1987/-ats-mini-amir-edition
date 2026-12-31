# AMIR EDITION: Diamond Dual Boot installation profile

**Status:** OSPI 16 MiB Diamond-safe application image rebuilt and artifact-audited; QSPI build and lint checks pass; LilyGO CI and device partition-table reconciliation/on-device acceptance remain pending.  
**Target:** ATS Mini V4, ESP32-S3 N16R8, Diamond Dual Boot, 16 MiB flash.  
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
2. Holding the encoder during startup does not invoke the factory-preferences reset path.
3. `prefsInvalidate()` and `nvsErase()` do not erase settings.
4. `diskInit()` ignores the legacy storage-version marker in safe mode and attempts to mount shared LittleFS directly. It never formats the volume or writes the legacy version marker; if mounting fails, it returns without formatting. This keeps AMIR's isolated files available on a fresh slot without risking the shared volume.
5. AMIR's splash image uses `/amir-splash.png`, avoiding the shared Diamond boot-image path.
6. AMIR reception-history files retain their dedicated `/amir-history-*` names.

The normal OSPI/QSPI/LilyGO profiles are not all converted to Diamond-safe mode. The Diamond-safe define is applied to the OSPI build target only.

## Installation package rules

After a successful build and artifact audit:

- Use only the raw OSPI application `.bin` for Diamond's **Install firmware into Slot A/B** action.
- Do not flash the generated bootloader, partition-table, `boot_app0`, or merged image.
- Do not use Clean Install, Full Restore, or any action that replaces the boot manager.
- Keep the known-good firmware in the other slot.
- Verify the final application image size is below the 16 MiB Diamond limit and record SHA-256 before installation.
- Do not use AMIR's built-in OTA. Future updates must be performed through Diamond's slot-aware installer for the same selected slot.

## Remaining acceptance gates

- [x] Complete the OSPI firmware build with the Diamond-safe define (`FlashSize=16M`).
- [x] Rebuild OSPI after the safe LittleFS mount fix (`da63b098a5f5436380e10ce6f1f147c882d272f5`).
- [x] Verify the rebuilt app image: 1,993,344 bytes, `ATSM` at offset 288, ESP image magic `0xE9`, and SHA-256 `92335c7c411f351033fefe8681013360682c8bb4e72db2ef5aa99e218a2a4271`.
- [x] Confirm the raw OTA artifact and extracted application image have identical SHA-256; package only the application `.bin` in `AMIR-EDITION-Diamond-Slot-App-OSPI-v2.51-1043.zip`.
- [x] Confirm the application image is below the published 3,670,016-byte 16 MiB Diamond slot limit.
- [x] Complete QSPI CI build (repository-wide check; Diamond-safe define remains OSPI-only).
- [ ] Complete LilyGO CI build (not required for the OSPI receiver target, but retained as a repository-wide build check).
- Reconcile the actual on-device partition table from the user's full-flash backup with the published Diamond 16 MiB layout.
- Confirm the installed Diamond version and the empty destination slot.
- Install only after the above checks pass.
- Perform first boot and functional tests when the radio is available.

No flash, bootloader, partition-table, eFuse or hardware write is authorized by this profile document.
