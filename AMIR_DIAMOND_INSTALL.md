# AMIR EDITION: Diamond Dual Boot installation profile

**Status:** Prepared in source; firmware build and device acceptance are pending.  
**Target:** ATS Mini V4, ESP32-S3 N16R8, Diamond Dual Boot, 16 MiB flash.  
**Build profile:** OSPI + `FlashSize=16M` + `AMIR_PERSIAN_TEXT_LOW_STACK` + `AMIR_DIAMOND_SAFE_SLOT`.

## Safety objective

Install AMIR EDITION as an ordinary application image into one Diamond application slot. Do not replace the Diamond boot manager, bootloader, partition table, or the other application slot.

The Diamond profile is deliberately conservative because Diamond's 16 MiB layout shares LittleFS between slots and maps the `settings` partition separately for each slot.

## Published Diamond 16 MiB layout

Diamond's public ATS Mini documentation describes these application slots:

- App 0 / Slot A: `0x010000`
- App 1 / Slot B: `0x390000`
- Maximum application image: `3,670,016` bytes for the 16 MiB model.
- Shared LittleFS partition: `0xA00000`.
- Slot-specific `settings` NVS partitions are selected through the active partition table.

References:
- https://diamondradio.web.app/atsmini.html
- https://github.com/khanfar/diamond-radio-ats-mini

The exact active partition table on the user's receiver must still be reconciled with the full-flash backup before writing. The repository's ordinary `ats-mini/partitions.csv` is an 8 MiB receiver layout ending at `0x800000`; it is not the Diamond 16 MiB partition table and must never be flashed as part of this slot installation.

## Diamond-safe compile-time behavior

When `AMIR_DIAMOND_SAFE_SLOT` is enabled:

1. Built-in ATS Mini OTA upload and network-update entry points reject updates. Use the Diamond manager's slot-aware installer/update path instead. The ordinary ATS Mini updater can target the opposite slot.
2. Holding the encoder during startup does not invoke the factory-preferences reset path.
3. `prefsInvalidate()` and `nvsErase()` do not erase settings.
4. `diskInit()` never formats LittleFS. If the existing shared volume cannot be mounted or its storage version is incompatible, it fails closed and leaves the volume untouched.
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

- Complete the OSPI firmware build with the Diamond-safe define.
- Verify image metadata, exact byte size, artifact contents and SHA-256.
- Reconcile the actual on-device partition table from the user's full-flash backup with the published Diamond 16 MiB layout.
- Confirm the installed Diamond version and the empty destination slot.
- Install only after the above checks pass.
- Perform first boot and functional tests when the radio is available.

No flash, bootloader, partition-table, eFuse or hardware write is authorized by this profile document.
