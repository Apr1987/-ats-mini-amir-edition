# BOOT HUB boot-chain design

Status: architecture study only. No partition-table migration, device flash write,
or project-image execution has been authorized or performed.

## Unresolved architecture fork: project storage vs bootable app slots

A cross-document audit found two incompatible storage proposals:

- `boot-hub/MULTI_PROJECT_STORAGE.md` currently describes a **pool of fixed ESP-IDF app partitions**. Its allocator prototype, `tools/boot-hub/project_allocator.py`, selects an empty app partition for each installed project.
- This boot-chain proposal describes **one bootable `ota_0` plus a separate data partition containing stored project images**. The manager copies the selected stored image into `ota_0` before launch.

These are not interchangeable descriptions of one layout. They imply different storage allocators, install/update transactions, boot-selection behavior, and failure recovery.

### Alternative A: multiple bootable app partitions

- Keep multiple project images directly in app partitions.
- The stock ESP-IDF selector may fall back across other OTA app slots when a selected image is invalid. That can boot a different installed project than the user requested unless the boot policy/selector explicitly prevents it.
- The current fixed boot record only permits OTA slot 0. The bootloader hook does not yet select arbitrary project partitions.
- This alternative requires a deliberate multi-app boot-selection design and new failure-injection tests before the current allocator can be connected to runtime.

### Alternative B: one bootable project slot plus a stored-image pool

- Keep Factory as the stable manager and exactly one bootable project partition, `ota_0`.
- Store installed project image bytes in a separate data-storage pool. These stored images are **not directly executable by the stock bootloader**.
- On launch, stage the chosen image into `ota_0`, validate it, commit the one-shot launch request, then hand off.
- The allocator must describe data-storage extents/files, not ESP-IDF app partitions. Installation into the data pool and launch staging into `ota_0` are separate transactions with separate interruption/recovery behavior.
- Capacity is limited by the actual data partition and filesystem/extent design; it must not be inferred from unpartitioned flash.

**Current code status:** `project_allocator.py` is a host-only prototype for Alternative A. It is not connected to the manager runtime and must not be treated as the allocator for Alternative B. The current boot-chain document is evaluating Alternative B, but neither a final partition map nor a storage format has been approved. No allocator, partition table, or runtime path is being silently switched by this note.

**Decision gate:** select one storage architecture before implementing a production installer, registry adapter, or project launch path. Do not mix the app-slot allocator from Alternative A with the single-`ota_0` launch protocol from Alternative B.

## Native ESP-IDF signed-app verification candidate

A further review of the pinned ESP-IDF 5.5.6 documentation found a way to reuse Espressif's own app-signature validation instead of writing a second ESP image signature verifier:

- ESP32-S3 supports the RSA-based Secure Boot V2 app-signing scheme.
- ESP-IDF exposes `CONFIG_SECURE_SIGNED_APPS_NO_SECURE_BOOT` to require signed app images without enabling hardware Secure Boot.
- `CONFIG_SECURE_SIGNED_ON_UPDATE_NO_SECURE_BOOT` verifies signatures when ESP-IDF OTA/image-verification APIs are used. With this enabled, the OTA path can reject an unsigned or invalidly signed app image.
- `esp_ota_end()` finalizes an OTA write and validates the new app image. `esp_ota_resume()` is also documented for resuming an interrupted write to an OTA app partition.
- `CONFIG_SECURE_SIGNED_ON_BOOT_NO_SECURE_BOOT` is a separate boot-time verification option and needs its own threat-model decision.

This is **not hardware Secure Boot**: Espressif explicitly notes that signed-app verification without hardware Secure Boot does not prevent physical replacement of the bootloader. It can protect against network-delivered image substitution, but not a physical attacker who can rewrite the boot chain. The manager's catalogue/manifest still needs its own authenticated signature; the app-image signature does not authenticate catalogue URLs or release metadata.

Pinned documentation:
- [ESP-IDF 5.5.6 ESP32-S3 Kconfig: signed app options](https://docs.espressif.com/projects/esp-idf/zh_CN/v5.5.6/esp32s3/api-reference/kconfig-reference.html#config-secure-signed-apps-no-secure-boot)
- [ESP-IDF 5.5 OTA API: OTA image validation, signature checks and resume](https://docs.espressif.com/projects/esp-idf/en/release-v5.5/esp32s3/api-reference/system/ota.html)

**Additional v5.5.6 source finding for Alternative B:** `esp_image_verify()` accepts a raw `esp_partition_pos_t { offset, size }` and is not type-restricted to OTA app partitions. With signed-app verification enabled, it can therefore be prototyped against a signed ESP app image stored as bytes in a data-pool extent. The no-hardware-Secure-Boot application verifier obtains its trusted key digest from the currently running signed app, so the first Factory manager image is the trust root and must be provisioned through a trusted bootstrap path. This is a software trust chain, not physical tamper resistance. `esp_ota_begin()` remains restricted to OTA app partitions; data-pool download/staging must use a separate bounded partition writer, then verify the staged extent with `esp_image_verify()`, and only afterward stage the selected image into OTA0 through the OTA APIs. No such adapter has been implemented or tested yet. The app signature still does not authenticate catalog metadata or bind an external project ID/version to the image by itself.

**Reuse decision:** prefer the official signed-app mechanism for project app images if its RSA signing workflow, compatibility with the first manager image, boot-time policy, and binary-size impact pass a dedicated CI prototype. Do not enable these Kconfig options in the current production profiles yet. All app images that the chosen policy requires to be signed must be signed, including the initial manager image. Keep the signing private key outside the repository and device. Measure app/bootloader size and verify OSPI/QSPI builds before considering adoption.

## Verified ESP-IDF 5.5.6 behavior

The implementation is pinned to ESP-IDF v5.5.6. Source inspection confirms:

1. `call_start_cpu0()` calls `bootloader_init()`, then the weak
   `bootloader_after_init()` hook, then (when enabled) the Deep Sleep fast
   path, then normal partition selection.
2. `bootloader_utility_get_selected_boot_partition()` reads both OTA data
   sectors. With rollback enabled it changes any `PENDING_VERIFY` record to
   `ABORTED`; when it selects a `NEW` record it changes it to
   `PENDING_VERIFY`.
3. With normal selection, the raw sequence maps to
   `(ota_seq - 1) % app_count`.
4. `bootloader_utility_load_boot_image()` tries partitions backwards from the
   selected index through Factory, then forwards through remaining OTA slots.
   With multiple populated OTA slots, a failed requested image can therefore
   start a different project.
5. The bootloader flash API uses 4 KiB erase sectors. Encrypted writes require
   destination address and size to be 32-byte aligned; the source buffer is
   encrypted in place. Reads require 4-byte alignment and can request
   transparent decryption.
6. `CONFIG_BOOTLOADER_SKIP_VALIDATE_IN_DEEP_SLEEP` invokes a fast path after
   the after-init hook. It must remain disabled for the initial manager/project
   hand-off design.

Relevant pinned source:
- [bootloader_start.c](https://github.com/espressif/esp-idf/blob/v5.5.6/components/bootloader/subproject/main/bootloader_start.c)
- [bootloader_utility.c](https://github.com/espressif/esp-idf/blob/v5.5.6/components/bootloader_support/src/bootloader_utility.c)
- [bootloader_common_loader.c](https://github.com/espressif/esp-idf/blob/v5.5.6/components/bootloader_support/src/bootloader_common_loader.c)
- [bootloader_flash_priv.h](https://github.com/espressif/esp-idf/blob/v5.5.6/components/bootloader_support/bootloader_flash/include/bootloader_flash_priv.h)
- [esp_rom_crc.h](https://github.com/espressif/esp-idf/blob/v5.5.6/components/esp_rom/include/esp_rom_crc.h)

## Current CI-built partition layout (verified artifact)

The successful ESP-IDF 5.5.6 run [52239619677](https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/52239619677) produced OSPI and QSPI artifacts with identical effective configuration and partition tables. The downloaded build artifacts were inspected directly:

- Flash size configured by CI: 8 MiB.
- Partition-table offset: `0x8000`.
- `nvs`: data/NVS, offset `0x9000`, size `0x6000`.
- `phy_init`: data/PHY, offset `0xF000`, size `0x1000`.
- `factory`: app/factory, offset `0x10000`, size `0x100000` (1 MiB).
- No `otadata`, `ota_0`, or `ota_1` partition is present.
- `CONFIG_PARTITION_TABLE_SINGLE_APP=y` and
  `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE` is not set in both generated
  `sdkconfig` files.

This describes the CI build artifact, **not a verified readout of the user's
physical radio**. It is not permission to flash the generated partition table
or bootloader. The current BOOT HUB build has only its Factory application and
cannot yet perform an OTA project hand-off. The Factory + single-`ota_0`
layout described below remains a future architecture target, not the current
build configuration.

## Architecture decision under evaluation

Use the stock ESP-IDF second-stage bootloader and preserve a stable Factory
image for AMIR BOOT HUB. Keep exactly one bootable project partition, `ota_0`.
Store all installed project images in a separate data partition. Before launch,
the manager stages only the selected image into `ota_0` and verifies it with
the official ESP-IDF OTA image APIs.

This preserves multi-project installation while preventing the stock
multi-OTA fallback loop from selecting a different installed project. If
`ota_0` is invalid, stock fallback from OTA0 reaches Factory directly because
there are no other OTA app slots.

This is preferable to a custom image loader for the first hardware milestone.
The exact partition offsets and sizes remain undecided until physical Flash
capacity and the recovery path are confirmed. Current CI remains configured
conservatively for 8 MiB.

## Reuse before implementation

Existing code that should be extended, not duplicated:

- `FixedBootRecord` and `encodeFixedBootRecord()` /
  `decodeFixedBootRecord()`: fixed-size, heap-free record representation.
- `FixedBootControlStore`: two-copy journal with sequence ordering, CRC,
  inactive-slot erase/write, readback validation and torn-write recovery.
- `IBootRecordStorage`: storage abstraction for the journal.
- `BootPolicy`: project health and previous-run reconciliation logic.

The current Schema 2 record includes project IDs, an explicit launch phase,
and a numeric OTA slot (currently restricted to OTA slot 0).
`BootPolicy::decide()` keeps a valid `REQUESTED` marker durable and returns a
project launch decision without converting it to `RUNNING`. This policy is
covered by host tests, but no production caller currently connects it to the
manager UI, persistent store, or bootloader hand-off.

## Shared wire format v2

A common C module now defines the application/bootloader wire contract:

- 224 bytes total, 32-byte aligned for encrypted bootloader writes.
- Magic `ABH2`, schema 2, explicit serialized length.
- Sequence at bytes 8..15; phase and OTA slot at bytes 16..17.
- Six 32-byte project IDs at bytes 20..211, preserving every existing ID.
- Fault counter at bytes 212..215; reserved bytes 216..219 must be zero.
- CRC32/ISO-HDLC over bytes 0..219 at bytes 220..223.
- CRC check vector `123456789` = `0xCBF43926`.
- Phase/slot invariants are checked by the codec. Only OTA slot 0 is legal.
- Sequence ordering uses modular 64-bit comparison; the half-range case is
  explicitly ambiguous and rejected by the caller.
- Schema 1 is rejected, never silently reinterpreted as schema 2.

The shared C codec is now wired into both C++ record wrappers and the fixed
journal. The dynamic `BootControlStore` delegates to the fixed-size store,
which keeps the journal path heap-free and avoids duplicate serialization and
CRC implementations. Host tests exercise the shared wire codec and both store
interfaces.

## Intended transaction (not yet implemented)

The following is the target transaction, not a description of current runtime
behavior. The bootloader hook remains a read-only partition/`otadata` inspection
probe. It does not yet include or call the shared wire codec, read or decode
the boot-control journal, erase or write OTA selection metadata, commit
`RUNNING`/`RETURN_MANAGER`, or alter the selected boot target. The shared
selector is currently used by the host-tested C/C++ record path; bootloader
linkage is deferred until a physical journal location and bounded read path
are approved. The manager application currently initializes the display,
encoder, Wi-Fi UI and main UI loop; it does not yet instantiate a production
`IBootRecordStorage` adapter or invoke `BootPolicy` for project launch.

The manager copies the selected stored project image into `ota_0` using
`esp_ota_begin()`, `esp_ota_write()`, and `esp_ota_end()`. It does not set
the boot partition during staging. Verification is required at both sides of
the copy: first verify the stored data-pool extent, then independently verify
the final OTA0 contents (signature, exact image length and authenticated
digest) after write/read-back. A valid source image does not prove that the
copy into OTA0 is intact. Only after final OTA0 verification succeeds may the
manager commit a `REQUESTED` boot-control record and reboot.

The after-init hook then owns the one-shot hand-off:

- `IDLE`: ensure OTA selection metadata is erased; normal boot goes to Factory.
- `REQUESTED`: clear and verify both OTA data sectors; write and verify a
  valid OTA selection for `ota_0`; then commit `RUNNING`; return to the
  stock selector.
- `RUNNING`: on the next reset, clear and verify both OTA data sectors first;
  then commit `RETURN_MANAGER`. Stock selection goes to Factory.
- `RETURN_MANAGER`: keep OTA data erased and allow Factory to boot.
- Invalid/unreadable journal: attempt to clear OTA data and fall back to
  Factory; report the journal fault in the manager for recovery.

The order matters. When returning from a project, clearing OTA metadata must
happen before clearing the persistent running marker. If power fails during
the erase, the marker remains and the next boot retries. If power fails after
the erase but before the phase update, the next boot repeats the harmless
erase and still returns to Factory.

When launching, the request remains durable while OTA metadata is prepared.
If power fails after writing OTA selection but before committing `RUNNING`,
the `REQUESTED` marker remains; the next hook clears the partial/stale OTA
selection and safely retries. This avoids recording an attempted project run
before the stock selector is actually allowed to consume the OTA selection.
A power loss after the `RUNNING` commit but before the stock selector executes
is conservatively treated as a failed/uncertain launch on the next boot.

## Compatibility constraints

- Keep `CONFIG_BOOTLOADER_SKIP_VALIDATE_IN_DEEP_SLEEP` disabled for the first
  implementation.
- Do not enable `CONFIG_BOOTLOADER_APP_ANTI_ROLLBACK` with this proposed
  Factory-manager layout without a separate design review. ESP-IDF's
  anti-rollback selection path has different assumptions and explicitly
  expects no Factory partition.
- Keep secure boot / Flash Encryption decisions separate from the initial
  boot-chain proof. If encryption is enabled, implement the aligned encrypted
  read/write path and test it on a disposable board before migration.
- Keep the bootloader's OTA metadata as a stock ESP-IDF structure and let the
  stock selector validate it. Do not call the stock selector from the hook:
  it can mutate rollback metadata.
- A project that boots successfully should use the supported OTA-valid
  confirmation API if rollback is enabled. BOOT HUB's own journal remains the
  authority for project health and return-to-manager policy.

## Recovery escape-hatch alternative under review

A source-level review of [UnleashedATS](https://github.com/Danucosukosuko/UnleashedATS) found a standard ESP-IDF recovery mechanism that may be useful independently of the project-launch protocol:

- Reserve a dedicated application partition with subtype `test`.
- Enable `CONFIG_BOOTLOADER_APP_TEST` in the second-stage bootloader.
- Configure a physical GPIO and hold duration with `CONFIG_BOOTLOADER_NUM_PIN_APP_TEST`, `CONFIG_BOOTLOADER_APP_TEST_PIN_LEVEL`, and `CONFIG_BOOTLOADER_HOLD_TIME_GPIO`.
- The stock bootloader starts the TEST app when the GPIO condition is held through reset. After the recovery app releases the pin and reboots, normal Factory/OTA selection resumes.
- A running application can deliberately enter this recovery path by holding the same GPIO low across `esp_restart()`.

Pinned ESP-IDF 5.5.6 documentation:
- [Boot from TEST firmware](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32/api-guides/bootloader.html#boot-from-test-firmware)
- [CONFIG_BOOTLOADER_APP_TEST](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32/api-reference/kconfig-reference.html#config-bootloader-app-test)

This is a candidate for a *manual/physical recovery escape hatch*, not a replacement for the AMIR boot-control journal or one-shot project handoff. It requires a dedicated TEST app partition, a separately built recovery image, and verified GPIO electrical behavior. ESP-IDF documents this option as unavailable when app anti-rollback is enabled. The ATS Mini encoder button is associated with GPIO21 in the reviewed UnleashedATS source, but the actual board revision, pull-up behavior, boot-time pin state, and interaction with the current manager must be verified before selecting that pin.

The UnleashedATS 8 MiB table is not compatible with this repository's current receiver table: it reduces each app slot to 0x260000 and places TEST recovery at 0x4D0000. Do not copy its offsets. Its `CONFIG_BOOTLOADER_SKIP_VALIDATE_IN_DEEP_SLEEP=y` setting is also not adopted; the current AMIR boot-chain design requires the after-init hook to run on every normal boot.

**Status: research only.** No TEST partition, GPIO boot option, or recovery image has been added to the current partition table or bootloader configuration.

## Failure-injection matrix to implement

| Interruption point | Required next-boot result |
|---|---|
| While copying project into OTA0 | Factory manager; no OTA request |
| After source extent verifies but OTA0 copy is corrupted | Final OTA0 verification fails; Factory manager; no OTA request |
| After OTA0 copy succeeds but final verification/read-back fails | Factory manager; no OTA request |
| After final OTA0 verification, before REQUESTED commit | Factory manager; user can retry |
| During inactive journal-sector erase/write | Previous valid journal copy remains readable |
| After REQUESTED commit, before reset | Factory manager until reboot |
| While hook clears stale OTA data | REQUESTED remains; retry on next boot |
| After OTA selection write, before RUNNING commit | REQUESTED remains; clear OTA data and retry |
| During RUNNING journal commit | REQUESTED or RUNNING remains valid; never boot an unrelated project |
| After RUNNING commit, before stock selection | Factory manager on next reset; launch outcome uncertain |
| During project execution | Next boot clears OTA and returns to Factory |
| During return-path OTA erase | RUNNING remains; next boot retries |
| After OTA erase, before RETURN_MANAGER commit | Next boot repeats erase and returns to Factory |
| Corrupt/unsupported journal schema | Do not launch a project; attempt Factory fallback |

## Implementation gates

1. Add host tests for schema-v2 wire compatibility, sequence wrap policy,
   invalid slot rejection, and power cuts at every journal/OTA transition.
2. Integrate both C++ record wrappers with the shared C codec; keep the fixed
   representation heap-free.
3. Implement and test a production application storage adapter. Its blank
   check must inspect each complete physical erase unit; no physical region
   has yet been approved or allocated.
4. Add a bootloader-side journal reader and bounded writer using the shared
   C-compatible codec and bootloader-safe flash APIs.
5. Implement the one-shot `REQUESTED` / `RUNNING` / return-to-manager
   transaction, with host failure-injection tests at every write boundary.
6. Add a partition-table audit for exactly one OTA app slot plus Factory.
7. Prove OSPI and QSPI builds and inspect bootloader/app sizes.
8. Verify Flash ID, full-chip backup, verified restore, recovery and boot logs
   on a sacrificial/test board.
9. Only then consider migration on the user's ATS Mini V4.

No physical flash write, partition migration, or hardware boot test has been
performed as part of this design study.


## Rollback semantics clarification (ESP-IDF v5.5.6, 2026-12-29)

This section supersedes any interpretation that places the manager in OTA0 and a project in OTA1. That two-OTA arrangement is **not the selected direction** for the current design study.

The existing Alternative B remains the preferred proof-of-concept direction:

- Factory contains the stable AMIR BOOT HUB manager.
- Exactly one OTA app partition (OTA0) is used as the executable project slot.
- Installed project images remain in a separate data pool and are not directly bootable.
- The manager validates the stored image, stages it into OTA0, verifies the final OTA0 bytes, commits the launch journal, and requests OTA0 boot.
- The ESP-IDF bootloader's Factory fallback remains available when the sole OTA app is invalid/aborted or OTA selection data is erased.

Why not add OTA1 now: the stock bootloader's normal fallback search can select another populated OTA app slot after a selected image fails validation. Without a project-aware selector, that may start a different project than the user requested. A second OTA slot also consumes 3 MiB in the current capacity sketches and does not solve the multi-project storage problem by itself.

### Exact v5.5.6 rollback behavior

The pinned ESP-IDF v5.5.6 OTA guide states:

- Only OTA app partitions participate in application rollback; Factory is not itself rolled back.
- With `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`, an app selected via OTA is marked NEW, then PENDING_VERIFY on first boot.
- If the app resets before it confirms validity, the bootloader marks it ABORTED and selects another bootable application. With this design's single OTA slot, Factory is the intended fallback.
- The manager can inspect an invalid/aborted OTA image using `esp_ota_get_last_invalid_partition()` and deliberately reselect it with `esp_ota_set_boot_partition()` when the user requests another attempt.
- The manager must not attempt a new `esp_ota_begin()` while its own running image is PENDING_VERIFY; the v5.5.6 API explicitly returns `ESP_ERR_OTA_ROLLBACK_INVALID_STATE` until the running image is confirmed. This is not a problem for the Factory manager, which is not an OTA image.

Pinned source: [ESP-IDF v5.5.6 OTA guide](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32/api-reference/system/ota.html), especially App Rollback, Unexpected Reset, Booting Invalid/aborted Apps, and the `esp_ota_begin()` API notes.

### Important confirmation-policy constraint

The v5.5.6 guide describes application-controlled confirmation: the newly booted OTA app checks for PENDING_VERIFY, runs diagnostics, then calls `esp_ota_mark_app_valid_cancel_rollback()` or `esp_ota_mark_app_invalid_rollback_and_reboot()`. For BOOT HUB, confirmation must be a deliberate product policy, not an automatic assumption.

If we confirm the project VALID after startup, native OTA rollback no longer protects the remainder of its long-running session. If we leave it PENDING_VERIFY, any reset (including a deliberate return-to-manager reboot) causes rollback to Factory. That behavior may be useful for the first proof of concept, but it means every session is a trial session and needs a deliberate retry path. This is not equivalent to a permanent project installation or a durable per-project health policy.

The independent boot-control journal remains necessary for project identity, user-requested retry, fault counts, unhealthy marking, preferred project, and recovery decisions. OTA state is only the bootloader's app-slot validity mechanism; it is not the project's authoritative health database.

### Current implementation boundary

No change is made to either board's sdkconfig, current Factory-only BOOT HUB build, receiver partition table, or experimental candidate CSVs. In particular, `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE` remains disabled in current builds until a separate candidate build and its bootloader/app behavior are reviewed. No boot-selection API, OTA metadata, or flash write is introduced by this clarification.

### Required next proof

1. Build a disposable candidate with Factory manager + one OTA0 project slot + OTA data, and rollback enabled only in that candidate.
2. Confirm generated bootloader configuration uses the intended v5.5.6 rollback behavior.
3. Prove successful project boot remains PENDING_VERIFY until the chosen checkpoint.
4. Inject a reset before confirmation and verify Factory boots.
5. From Factory, explicitly reselect the ABORTED OTA0 project and verify a deliberate retry works.
6. Verify normal cooperative return, crash, watchdog, and power-cut paths against the independent boot-control journal.
7. Only after these tests, compare this native rollback-assisted flow with the custom bootloader-hook transaction already described above.

This remains an architecture/CI proof only. No physical device or production flash is touched.
