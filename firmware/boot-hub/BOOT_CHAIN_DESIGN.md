# BOOT HUB boot-chain design

Status: architecture study only. No partition-table migration, device flash write,
or project-image execution has been authorized or performed.

## Selected architecture: hybrid dynamic storage and execution

ADR-0002 supersedes the earlier binary A/B fork below. The product uses one
storage-independent project model and selects a supported execution backend
per project, board and boot-chain capability:

- **Managed repository:** installed projects are versioned records backed by
  independently allocated image extents. Project count is capacity-derived,
  not a fixed app-slot count.
- **Staged execution:** first implementation target. A verified project image
  is staged into the single supported OTA execution partition, the destination
  is independently verified, and only then is a one-shot launch requested.
- **Direct execution:** optional optimization for a project that has a
  dedicated app partition and a deterministic project-aware bootloader
  selector. It remains disabled until exact selection, fallback, rollback and
  recovery are proven.
- **External staged execution:** future provider only; it must still use a
  supported execution backend and does not imply external storage on ATS Mini.

The allocator for the managed data pool and any direct app-partition allocator
are distinct adapters. Never mix their physical extents or recovery rules.
The UI and installed-project identity remain storage-neutral.

The current receiver partition table is preserved. The CI profiles now target
that existing 8 MiB receiver map for the primary manager build; experimental
BOOT HUB candidate tables remain separate and are not production layouts.
No hardware table migration or flash write is authorized.

The user-supplied backup image has been decoded independently: its partition entries match `ats-mini/partitions.csv` and end at `0x800000`; the upper half of the 16 MiB file is erased. A separate owner-run read-only `esptool flash-id` probe on 2026-12-29 confirmed that the physical Flash is 16 MiB (manufacturer 0x46, device 0x4018), with 8 MiB AP_3v3 PSRAM. The active receiver partition map nevertheless remains 8 MiB and must not be migrated on the strength of capacity alone. The probe/eFuse baseline is recorded in [READ_ONLY_HARDWARE_DISCOVERY_2026-12-29.md](READ_ONLY_HARDWARE_DISCOVERY_2026-12-29.md). The eFuse reports Quad (four-line) Flash; this does not establish the PCB's PSRAM bus wiring or prove that the selected OSPI profile matches this unit.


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

## Historical CI partition layout and current profile correction

The older successful ESP-IDF 5.5.6 artifact [52239619677](https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/52239619677) used ESP-IDF's default single Factory partition of 1 MiB. That was a CI configuration mismatch: the receiver's actual repository partition definition is `ats-mini/partitions.csv`, with `app0` and `app1` OTA slots of 3 MiB each.

The primary OSPI/QSPI BOOT HUB profiles now explicitly reference the existing
`ats-mini/partitions.csv` for CI image-size validation. This does not modify
the receiver partition file. The experimental 8 MiB and 16 MiB BOOT HUB
candidate tables remain separate, non-production proposals. The 16 MiB
rollback candidate's Factory manager extent was increased to 1.25 MiB so the
current manager binary can fit; its boot-control and project-pool offsets were
shifted accordingly, and the pool remains bounded by the candidate's flash
limit.

The new profile configuration and candidate tables still require a complete
ESP-IDF 5.5.6 OSPI/QSPI CI pass. CI artifacts are not physical-radio readouts
and do not authorize a flash write or partition migration.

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

## Cooperative project health acknowledgement

The manager-side boot service now exposes
`BootControlService::confirmProjectHealthy(project_id)`. A project may call
this only after its own startup and health checks succeed. The method accepts
the acknowledgement only when the durable journal is in `RUNNING`, the
running project ID exactly matches the caller, the launch slot is the primary
slot, and no pending request remains. It then commits `RETURN_MANAGER` to the
alternate journal sector with read-back verification. When the manager starts,
its existing reconciliation path records that project as last-known-good and
returns the journal to `IDLE`.

A mismatched project ID, stale request, duplicate acknowledgement, or any
other journal phase is rejected without a write. Projects that do not call the
cooperative API are not automatically considered healthy; reset-based fault
accounting remains the fallback. This is a software handshake, not a generic
watchdog or proof that arbitrary third-party project code is healthy. Each
launchable project must integrate the API and choose a meaningful point after
its own initialization checks.

Host tests cover exact-ID binding, rejected mismatches, durable
`RETURN_MANAGER`, and manager-side last-known-good reconciliation. Physical
power-cut testing of each journal transition is still required before enabling
project execution on hardware.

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

## Historical staged-OTA handoff proposal (superseded by the Direct prototype below)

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

This rollback clarification does not enable rollback or add boot-selection writes. The primary OSPI/QSPI profile defaults now reference the existing receiver partition table for CI image-size validation; they do not edit or migrate that table. The experimental candidate CSVs remain CI-only and are not deployed. In particular, `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE` remains disabled in the primary profiles until a separate candidate build and its bootloader/app behavior are reviewed. No boot-selection API, OTA metadata mutation, or physical flash write is introduced by this clarification.

### Required next proof

1. Build a disposable candidate with Factory manager + one OTA0 project slot + OTA data, and rollback enabled only in that candidate.
2. Confirm generated bootloader configuration uses the intended v5.5.6 rollback behavior.
3. Prove successful project boot remains PENDING_VERIFY until the chosen checkpoint.
4. Inject a reset before confirmation and verify Factory boots.
5. From Factory, explicitly reselect the ABORTED OTA0 project and verify a deliberate retry works.
6. Verify normal cooperative return, crash, watchdog, and power-cut paths against the independent boot-control journal.
7. Only after these tests, compare this native rollback-assisted flow with the custom bootloader-hook transaction already described above.

This remains an architecture/CI proof only. No physical device or production flash is touched.


## Current Direct boot prototype and actual runtime boundary (2026-12-29)

This section supersedes the older read-only-hook description and the staged-OTA handoff sequence above. The staged OTA0 flow remains a historical design alternative; it is **not** the current device-side launch implementation. The current candidate layout reserves OTA0 for BOOT HUB manager update/rollback. Do not stage project images into OTA0 or share the manager recovery slot without a separately approved partition and boot-chain redesign.

### Implemented prototype path

The bootloader_after_init hook now calls amir_bootloader_try_project_boot() before the read-only OTA diagnostic probe. The selector is compiled into the BOOT HUB bootloader component and performs the following when every gate is enabled:

1. Requires CONFIG_AMIR_BOOT_HUB_DIRECT_EXECUTION and ESP-IDF RSA signed-app verification for validation, boot-time loading and update-time verification. The Direct Kconfig option defaults to disabled.
2. Loads and validates the partition table, then finds the exact bootctl data partition (subtype 0x41, 8 KiB) and project_pool data partition (subtype 0x40).
3. Reads both fixed-size boot journal records with the shared C wire codec and selects the newest unambiguous valid record.
4. For a REQUESTED record, selects the newest valid redundant project-registry bank, validates the requested project's record, board mask, state, extent bounds, image size and SHA-256 text.
5. Runs ESP-IDF signed-app image verification against the exact project-pool extent, requires the parsed image length to equal the registry image length, and independently hashes the stored extent with bootloader_common_get_sha256_of_partition(). The calculated digest must match the registry's authenticated package digest.
6. Writes RUNNING to the inactive boot-journal erase sector, reads it back and validates the shared wire record before handoff.
7. Supplies the verified extent as the bootloader TEST image position and invokes the ESP-IDF boot-image loader. Any selector preflight failure (partition, journal, registry, signature, digest or RUNNING-record commit) declines the request and continues to the manager selection path in the same boot. Once the non-returning ESP-IDF TEST_APP_INDEX loader is called, a second-stage image-load failure triggers a bootloader reset rather than returning to that selector; because RUNNING was durably committed first, the next boot does not retry the project and selects the manager.

The application-side EspPartitionBootRecordStorage, BootControlStore and BootControlService are also wired in app_main(). When the optional bootctl partition is present, the manager loads the journal, cancels an unconsumed REQUESTED record, reconciles a previous RUNNING/RETURN_MANAGER state, and initializes a journal only when both physical sectors are confirmed blank. The project registry and image store are discovered independently; the allocator is reconstructed from the committed registry.

The application computes bootloader_execution_ready from the Direct selector Kconfig option, RSA signed-app policy, signed-on-boot and signed-on-update gates, a usable journal, and a reconstructed project pool. The checked-in profiles leave the Direct selector disabled and do not provision the production signing policy, so this gate evaluates false by default. Therefore the UI cannot commit a project launch request, and the bootloader selector returns immediately under the default configuration. The prototype reader/writer and handoff code are present and build-checked, but the project-launch path is **not enabled or physically validated**.

### Important boundaries and remaining proof obligations

- The project-pool selector does not mutate OTA selection metadata. ESP-IDF OTA state remains reserved for manager update/rollback. The staged OTA0 adapter and end-to-end staged handoff are not implemented.
- The application-side HTTPS package source, signed-catalog digest verifier, bounded flash image store, read-back verifier and redundant project registry are implemented. Online install remains unavailable until a production catalog URL and public trust key are provisioned.
- The registry bank format is version 2. Its CRC range is shared with the bootloader reader: bytes from offset 4 (the version field) through the last registry record are covered; the magic word is excluded. Version-1 banks using the earlier, mismatched CRC range are rejected rather than silently reinterpreted. Host tests assert this exact cross-component range.
- The bootloader checks both ESP-IDF signed-app authenticity and the exact SHA-256 recorded for the project image. Registry CRC alone is not treated as publisher authentication.
- The bootctl and project_pool candidate partitions are not selected by the receiver's active partition table. The 8 MiB and 16 MiB CSVs remain experimental CI candidates only.
- The 16 MiB candidate's OTA0 is 1.25 MiB. It cannot stage every supported image up to 6 MiB, which is why the current Direct proof path is the feasibility focus for larger projects.
- No production trust root is provisioned, no secure-signing key is embedded, and no physical Flash write, boot, rollback, power-cut or recovery test has been performed.

Before enabling Direct, the exact OSPI/QSPI PCB revision, JEDEC Flash identity, active partition table, signed-app trust configuration, bootloader image size, boot-time stack/heap, journal-sector power-loss behavior and return-to-manager behavior must all be validated on sacrificial hardware. The current fail-closed defaults remain mandatory until those gates pass.
