# AMIR EDITION: Diamond Dual Boot installation profile

**Status:** All repository CI checks for the current AMIR EDITION head passed; the current OSPI application artifact was downloaded and integrity-checked. Device-side partition reconciliation and on-device acceptance remain pending.  
**Target:** ATS Mini V4, ESP32-S3 N16R8, Diamond Dual Boot v2.4, 16 MiB flash (device state still requires fresh verification).  
**Build profile:** OSPI + `FlashSize=16M` + `AMIR_PERSIAN_TEXT_LOW_STACK` + `AMIR_DIAMOND_SAFE_SLOT`.

## Safety objective

Install AMIR EDITION as an ordinary application image into one Diamond application slot. Do not replace the Diamond boot manager, bootloader, partition table, or the other application slot.

The Diamond profile is deliberately conservative because Diamond's documented 16 MiB layout shares LittleFS between slots and is expected to map `settings` separately for each slot. The exact mapping on this receiver has not yet been verified.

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

## Flash and PSRAM interface clarification

The `esp32s3-ospi` profile name must not be read as a claim that the external Flash itself runs in Octal mode. Its build properties explicitly select `FlashMode=qio` for Flash and `PSRAM=opi` for PSRAM. The read-only hardware discovery record reports a Quad Flash interface, which is consistent with the configured QIO Flash mode rather than a contradiction. The recorded probe does not independently prove the board-level PSRAM bus wiring or runtime OPI PSRAM operation; that remains part of device-side validation. Do not change the interface settings based only on the profile name.

## Diamond-safe compile-time behavior

When `AMIR_DIAMOND_SAFE_SLOT` is enabled:

1. Built-in ATS Mini network updates and direct multipart firmware uploads reject updates with HTTP 403 and explicit Diamond guidance. Use the Diamond manager's slot-aware installer/update path instead. The ordinary ATS Mini updater can target the opposite slot.
2. Holding the encoder during startup does not invoke the factory-preferences reset path, and a stuck button cannot block startup waiting for release.
3. `prefsInvalidate()` and `nvsErase()` do not erase settings. **This does not disable ordinary Preferences writes.** The source audit identified these write paths through `STORAGE_PARTITION` (`settings`): `prefsSave()` and its band/memory helpers; startup default saves after failed version checks; `prefsSaveReceiverName()`; `Memories.cpp` label save/removal (`memlabels`); `Network.cpp` Wi-Fi credential and hidden-network writes; and `Web.cpp` network/login/SSID/password/hidden-network writes. Web configuration changes also queue ordinary settings saves. These writes are safe only if the active Diamond partition table maps `settings` to storage isolated for this application slot. Until that is proven from the current device backup, storage isolation is an installation blocker. If the partition is shared or cannot be proven isolated, the firmware needs a fail-closed persistence design before installation. This audit covers the identified storage implementation and call sites; it is not proof of the active device partition map.
4. `diskInit()` ignores the legacy storage-version marker in safe mode and attempts to mount shared LittleFS directly. It never formats the volume or writes the legacy version marker; if mounting fails, it returns without formatting. This keeps AMIR's isolated files available on a fresh slot without risking the shared volume.
5. AMIR's splash image uses `/amir-splash.png`, avoiding the shared Diamond boot-image path.
6. AMIR reception-history files retain their dedicated `/amir-history-*` names.

The normal OSPI/QSPI/LilyGO profiles are not all converted to Diamond-safe mode. The Diamond-safe define is applied to the OSPI build target only.

## Current CI and OSPI artifact

The PR branch has subsequent documentation-only follow-ups; they do not change the verified firmware source.  
Firmware source commit used for the verified image: `3888a3ea2e4c0063def8b2c332257d31e1adead8`.  
Firmware build: [Build Firmware #820](https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53056961891).  
Firmware-code PR validation: [AMIR BOOT HUB CI #1667](https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53056968007).  
On the earlier documentation-only snapshot `5bc6278`, [Lint run 53059288449](https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53059288449), [Unit tests run 53059294857](https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53059294857), and [Partition audit run 53059294880](https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53059294880) all passed. Later commits changed only this installation guide; the workflows do not trigger for this documentation path, so no new CI run is claimed for the latest doc-only commits. Firmware compilation was intentionally skipped on the PR validation event; the full firmware build results below apply to the unchanged source commit `3888a3e`.

- Native unit tests: passed.
- OSPI firmware build: passed.
- QSPI firmware build: passed.
- LilyGO T-Embed firmware build: passed.
- Workflow conclusion: success. The release job was skipped; no GitHub release is claimed.

Current OSPI OTA artifact:
- Artifact: [Download from workflow run](https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53056961891)
- Name: `ats-mini-v2.51-1048-g3888a3ea-ospi-ota.bin`
- Application image size: `1,992,480` bytes.
- Application image SHA-256: `10f89d7def9386ce0133fe100e31689a9d1e69480cae0c6703f51df97de0df60`.
- Downloaded artifact bytes were checked: ESP image magic `0xE9`; `ATSM` marker at offset `288`; SHA-256 matches the GitHub artifact digest.
- The image is below the published `3,670,016`-byte 16 MiB Diamond slot limit. This does not establish that the receiver currently has the matching Diamond partition map.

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
- [x] Download and verify current-head OSPI application artifact integrity (image header, marker offset, byte count and SHA-256).
- [ ] Reconcile the actual on-device partition table from a fresh full-flash backup of the current Diamond installation, including proof that `settings` is isolated for the target slot. Audit all Preferences namespaces against that mapping before installation.
- [ ] Confirm the installed Diamond version and the empty destination slot.
- [ ] Install only after the above checks pass.
- [ ] Perform first boot and functional tests when the radio is available, including Persian Yeh (`ی`), mixed Persian/Latin text, keyboard, RDS/station names, clipping, reception history, and splash image.

No flash, bootloader, partition-table, eFuse or hardware write is authorized by this profile document.
