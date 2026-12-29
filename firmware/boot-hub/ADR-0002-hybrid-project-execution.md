# ADR-0002: Hybrid dynamic project storage and execution

- Status: **Proposed for prototype; not accepted for device deployment**
- Date: 2026-12-29
- Supersedes: the provisional implementation preference in ADR-0001; it does not erase the A/B research
- Scope: AMIR BOOT HUB project storage, installation, launch, update and recovery
- Decision authority: project owner
- Safety: design and host-side validation only. No active partition table, production Kconfig, boot selection, flash write or device state is changed.

## 1. Decision summary

Adopt a **storage-independent project model with pluggable execution backends**.

A project is installed into the managed project repository as an independently identified, versioned and authenticated image. Its storage location is not assumed to be its execution location. At launch time the manager chooses an execution backend that is explicitly supported by the image, board profile and boot chain:

1. **Direct execution**: execute from a dedicated bootable app partition, but only where the partition table and a deterministic bootloader selector explicitly support that project.
2. **Staged execution**: copy the selected image from the project repository into the single standard OTA execution partition, verify the destination again, then request a one-shot launch.
3. **External staged execution**: a future optional storage provider may supply the source image, but the selected image still uses a supported execution backend. No external storage is assumed on current ATS Mini hardware.

The product-level registry and installer must not encode a fixed number of app slots or assume that every project is stored in OTA0. The current device-execution direction is Direct from the authenticated project pool. The Direct project-pool loader is the only project backend represented in the current device prototype and remains disabled. OTA0 is reserved for BOOT HUB manager update/rollback, not project staging. The host-only Staged model is not a device backend; a future staged design would require a separately allocated project execution partition and a new boot-chain/recovery review. Neither project execution path is approved for deployment until exact-project selection, return-to-manager, trust, interruption recovery and hardware gates pass.

This is not permission to combine the Alternative A allocator with the Alternative B staging code. Those are different physical allocators and must remain separate adapters behind common, storage-neutral contracts.

## 2. Why this improves on A and B

### Alternative A: multiple fixed bootable app partitions

Retain its useful property: a project already resident in a supported app partition can launch without a copy to OTA0.

Do not make its partition count or size classes the product's project-count model. Fixed app partitions remain a physical optimization for a subset of projects, not the only place where projects can be installed. The stock bootloader's fallback behavior must never silently launch a different project when the requested image fails.

### Alternative B: one OTA0 plus a project-image pool

Retain its useful property: independently managed project images can occupy a variable-sized repository, and the number of stored projects is based on actual capacity.

Improve it by avoiding an unconditional copy on every launch. The staged backend may reuse OTA0 only when its recorded project identity, version, exact image length and authenticated digest match the requested installation and the OTA0 bytes are independently verified. Otherwise it stages and verifies the selected image.

### Hybrid product behavior

The user sees one project catalogue and one set of install/update/remove/backup/restore operations. Storage and execution are implementation details selected by capability and policy. A project may be stored in the repository and staged for launch today, while a later board/bootloader combination may support direct execution without changing the project's identity or UI model.

## 3. Logical model and ownership boundaries

Keep these concepts distinct:

- **Catalog entry**: remote descriptive metadata. It is not proof of installation or trust.
- **Package**: downloaded bytes plus an authenticated manifest and publisher/signature information.
- **Installed project**: a locally committed, independently managed version with verified image identity.
- **Storage extent**: physical location and allocated length owned by a storage provider.
- **Execution target**: a bootable app partition or other explicitly supported target selected for one launch.
- **Boot-control record**: small, power-loss-tolerant one-shot handoff state. It is not the full project registry.

Recommended interfaces (names are conceptual; audit existing code before introducing them):

- `IProjectRepository`: enumerate, allocate, read, commit, retire and reclaim installed image extents.
- `IProjectRegistry`: atomically read/commit project identity, version, extent, digest, board profile and health state.
- `IImageVerifier`: authenticate manifest and publisher, calculate digest, validate ESP image structure and board compatibility.
- `IExecutionBackend`: report capabilities, prepare an exact project version, verify the final execution target and return a launch descriptor.
- `IBootHandoff`: commit and reconcile the existing one-shot boot request without owning project storage.
- `IRecoveryPolicy`: decide fail-closed return-to-manager behavior after an invalid image, interrupted transaction or failed health check.

Do not create parallel interfaces if an existing repository, verifier, boot service or storage abstraction already provides the same contract. Reuse and adapt only after a source audit.

## 4. Storage layout principles

The eventual physical layout may contain:

- protected Factory BOOT HUB manager;
- boot-control journal with two independently erasable records/sectors;
- project registry metadata with atomic commit/recovery;
- managed project-image pool;
- one standard OTA staging/execution partition for the first milestone;
- optional dedicated direct-boot app partitions only if proven useful and safe;
- explicit temporary, migration and recovery reserve.

No offsets, sizes, partition labels or flash capacity are approved here. The current receiver LittleFS and settings/NVS regions are active and must not be repurposed. OSPI and QSPI remain separate board profiles. Actual flash capacity must come from read-only JEDEC identification on the target board, not PSRAM size, a product label or a CI default.

For the project pool, prefer bounded, erase-aligned extents with explicit ownership and a recoverable allocation journal over treating an arbitrary filesystem file as bootable. A filesystem-backed provider may be evaluated separately, but its power-loss, fragmentation, wear and image-verification behavior must be demonstrated. An extent must be contiguous for the initial implementation unless a verified streaming loader is deliberately designed.

The repository must reserve space for metadata, alignment loss, update copy-on-write, interrupted-install cleanup and recovery. Do not report gross pool bytes as installable capacity.

## 5. Execution selection policy

The manager chooses a backend only after verifying the installed project descriptor and board compatibility.

### Direct backend

Direct execution is eligible only when all of the following are true:

- the exact target is represented by a valid app partition or a proven custom bootloader image source;
- the bootloader can select the exact project identity deterministically;
- a failed/invalid requested image returns to Factory and cannot fall through to a different installed project;
- the image is verified at its source and the selected boot target is verified before handoff;
- rollback, health confirmation and recovery are tested for OSPI and QSPI.

ESP-IDF's application-image verification accepting an offset/size pair is useful evidence for a verification prototype, but it does **not** by itself prove that the stock bootloader can load and execute an image from an arbitrary data-pool extent. A custom loader, mapping adapter and boot-control integration may still be required. Do not call an arbitrary raw extent directly bootable until that complete path is demonstrated.

### Staged backend

For the first milestone:

1. Read the committed installed-project record.
2. Verify its authenticated manifest, exact size, digest, signature, image structure and board variant.
3. If OTA0 already contains the exact requested project version and digest, verify OTA0 bytes and reuse it.
4. Otherwise stage into OTA0 using bounded writes and the supported ESP-IDF OTA path.
5. Read back and independently verify the final OTA0 image, including exact length and authenticated digest.
6. Only after final verification, atomically commit the one-shot launch request bound to project ID, version/digest and a unique request sequence or nonce.
7. Boot exactly that request or return to Factory. Never substitute another project silently.
8. On return, reconcile the request and update health state without destroying the last known-good installed package.

A valid source image is not proof that the staged destination is valid. Corruption between source verification and destination verification is a mandatory failure-injection test.

### Backend selection and fallback

Backend selection is explicit and deterministic. If Direct is unsupported or fails a preflight condition, Staged may be used only if the project explicitly permits it and capacity is available. If no backend is safe, refuse launch and preserve the installed package. Never downgrade security checks to make a project launch.

## 6. Install, update and uninstall transactions

- Download into an uncommitted temporary extent; do not expose partial packages as installed.
- Authenticate the manifest and verify the complete package before committing an installed entry.
- Use copy-on-write for updates: retain the previous known-good version until the replacement is fully verified and committed.
- Commit registry metadata only after image bytes are durable and read-back verified.
- On reboot, recover incomplete transactions from journal state; do not infer success from file presence.
- Uninstall first removes the project from launch eligibility and commits that registry change. Reclaim its extent only after proving that no active launch request, staged target, backup or rollback reference depends on it.
- Reuse freed extents only after erase verification and allocator-journal commit.
- Backup/restore must preserve project identity, version, board profile and authenticated digest; a restored image is re-verified before it becomes launchable.

The registry, repository allocator and boot-control journal are separate transactional domains. Define ordering and recovery between them rather than pretending one CRC-protected record makes the whole install atomic.

## 7. Security and recovery requirements

- Signed catalog metadata and signed package manifests are separate trust objects.
- Bind project ID, version, board variant, image format, exact image length and digest into authenticated metadata.
- Calculate hashes on-device or in a trusted host tool and verify signatures against a defined trust root. A caller-supplied Boolean or host-only receipt is not cryptographic enforcement.
- Keep the Factory manager and bootloader trust chain protected; document whether the root of trust is software-anchored or hardware-backed.
- Secure Boot, flash encryption and anti-rollback are separate production security decisions and must not be implied by this ADR.
- A failed download, pool commit, source verification, staging write, final verification, boot-record commit or first boot must leave a deterministic recovery route.
- Recovery must not erase the only known-good manager or the last known-good installed project.

## 8. Capacity and performance policy

Installed project count is variable and derived from usable capacity, not a hard-coded count. The UI reports actual allocatable bytes after alignment, metadata, temporary update space and recovery reserve.

For each board profile, measure:
- physical flash JEDEC ID and capacity;
- manager, bootloader and execution-partition sizes;
- maximum supported project image size;
- pool usable capacity and extent fragmentation;
- staging latency and bytes written;
- direct-launch latency where available;
- peak internal RAM, PSRAM, task stack and verifier workspace;
- erase counts / write amplification and expected endurance.

The 8 MiB and 16 MiB CSVs remain non-production candidates. The 16 MiB case is not available until physical flash identification proves it. Do not promise a fixed project count from the current arithmetic sketches.

## 9. Prototype plan and acceptance gates

### Phase 0: source and API feasibility (no device writes)

- Audit existing repository, allocator, installer, verifier seams, boot-control service and ESP-IDF 5.5.6 bootloader sources.
- Map existing code to the conceptual interfaces above and identify reusable pieces.
- Build a host-only model of storage extents, registry transactions, backend capability selection and interrupted-operation recovery.
- Prototype `esp_image_verify` on a signed app image stored in a data-partition extent using the pinned toolchain; distinguish successful verification from successful boot loading.
- Inspect stock bootloader selection/fallback control flow and specify the minimum custom hook required for exact-project direct execution.

### Phase 1: staged backend proof (host + CI first)

- Keep Factory + one OTA execution target as a candidate only, not an approved layout.
- Implement or extend host transaction tests for interrupted download, allocation, registry commit, OTA staging, final read-back verification and launch request.
- Test exact-project identity binding and ensure no fallback to another project.
- Add a verified OTA0 reuse path to avoid unnecessary writes when the exact image is already staged.
- Measure binary size, stack, RAM and timing before adding boot-critical code.

### Phase 2: direct backend feasibility

- Use a sacrificial test target and read-only geometry discovery first.
- Prove custom bootloader loading from a controlled extent, exact project selection, signature verification, failure return to Factory and power-cut recovery.
- Compare complexity, boot time, flash wear and memory against staged execution.
- Keep Direct disabled if it requires unsafe partition assumptions or compromises recovery.

### Phase 3: product integration

Only after the above gates pass: connect the real registry/repository provider to the UI, enable install/launch actions, approve a physical layout, and test on sacrificial hardware. Device migration or flashing requires separate explicit authorization.

## 9A. Existing-code reuse and host prototype boundary

The current repository already contains device-side boot-control building blocks. The hybrid prototype must reuse them rather than create a parallel boot-control implementation:

- `CatalogRepository` remains the online catalog's compact metadata/index layer. It is not the installed-project registry and must not be repurposed as persistent installation state.
- `BootControlService`, `BootControlStore`, `BootPolicy`, and `IBootRecordStorage` remain the device-side authority for one-shot launch intent, preferred project, last-known-good state and unhealthy-project policy.
- `EspPartitionBootRecordStorage` is the ESP partition-backed application adapter. The bootloader-side selector now uses the shared C wire codec to read the same two-slot journal and can commit a RUNNING record to the alternate sector when all Direct gates are enabled. Both adapters remain prototype-only until the optional partition layout and power-loss behavior are proven on hardware.
- The Python `RedundantProjectRegistry`, `RepositoryTransactionCoordinator`, `LaunchCoordinator`, `DynamicExtentAllocator` and execution-policy modules are host-only behavioral models. They are test oracles and must not be ported line-for-line as a second device subsystem.
- On device, the future installed-project provider should implement `IProjectAvailability` using the committed project registry, exact package metadata, board compatibility and executable-image checks. The existing `BootControlService::requestLaunch` must remain the only boot-intent write path.
- A device launch adapter may select a verified execution backend and then ask `BootControlService` to persist the exact project request. It must not bypass the existing policy checks or create a second boot journal.
- Device-side prototype code now exists for the erase-aligned project extent allocator, redundant persistent project registry, transactional repository writer, bounded image store/read-back verifier and Direct bootloader selector. These components are compiled and host-tested where applicable, but they are **not approved for device deployment**. Their presence in the prototype must not be mistaken for an approved partition map, provisioned trust root, enabled launch path or hardware-proven recovery system.

The Python host transaction model deliberately keeps image bytes and allocation bookkeeping in RAM. It covers verifier-bound input, aligned allocation, registry commit ordering, copy-on-write update, ambiguous-commit retention, failed-stage rollback, protected uninstall and idempotent version handling. Separately, the C++ device prototype now persists project records and image extents and reconstructs allocation from the committed registry at startup. The remaining proof obligations are the cross-domain atomic boundary with boot control, durable interrupted-install recovery under power loss, orphan reclamation, complete return-to-manager behavior and sacrificial-board validation.

## 10. Explicit prohibitions

Until separately reviewed and authorized:

- do not change `ats-mini/partitions.csv` or production partition tables;
- do not change production sdkconfig, bootloader selection, OTA metadata or boot-control writes;
- do not repurpose active LittleFS, settings/NVS, coredump or receiver app partitions;
- do not perform physical flash erase/write, firmware flashing or OTA;
- do not expose host-only allocator/installer models as device functionality;
- do not merge the existing Draft PR.

## 11. Decision status

This ADR is a proposed direction for the next prototype, not an accepted production architecture. The current prototype includes the host-tested storage-neutral project model, persistent project pool/registry, and a compile-checked Direct bootloader selector. Direct remains disabled. OTA0 is reserved for manager update/rollback; the staged Python module is only a host model and must not be treated as a device execution path. A separate staged execution partition would require a new approved layout and boot-chain design. The next device-execution milestone is to prove Direct on a sacrificial board. Any change to this decision must be based on bootloader source evidence, capacity measurements and recovery tests, not on the appeal of avoiding a copy operation.


## 12. Capacity and implementation correction (2026-12-29)

A review of the actual checked-in 16 MiB candidate CSV and device adapters found a material mismatch in the earlier planning text:

- The candidate `ota0` is **0x140000 bytes (1.25 MiB)**, not 3 MiB. The earlier 3 MiB OTA0 capacity assumption in ADR-0001 and the capacity study does not describe the current candidate CSV.
- The same candidate assigns **0x9AE000 bytes (9.6796875 MiB gross)** to `project_pool`, after the 64 KiB registry prefix and before extent alignment/reserve. This is repository capacity, not executable-slot capacity.
- The product's configured maximum project image remains 6 MiB. Although the candidate OTA0 is 1.25 MiB, it is reserved for BOOT HUB manager update/rollback and is not available for project staging. The current candidate therefore has no device Staged project backend. A future staged backend requires a separate project execution partition and an approved boot-chain/recovery design.
- The user has confirmed that the ATS Mini V4 has 16 MiB Flash. This is the design assumption for capacity planning, but read-only JEDEC identification and active partition-table capture are still required before any migration or production layout approval. The repository build profiles currently still describe 8 MiB.
- A custom bootloader project selector and project-pool image lookup already exist in `bootloader_components/amir_boot_hooks/project_boot_selector.c`. It validates an app image from a project-pool extent and invokes the ESP-IDF boot-image loader using the test-image position. This is a real prototype implementation, not proof of end-to-end device execution. It remains disabled by default behind `CONFIG_AMIR_BOOT_HUB_DIRECT_EXECUTION` and ESP-IDF RSA signed-app gates.
- The current application deliberately sets `bootloader_execution_ready = false`; UI launch requests therefore remain unavailable. This is the correct fail-closed behavior until the bootloader/application handoff, trust-key behavior, board variants, recovery and power-cut cases are proven together.

**Updated engineering direction:** retain the storage-independent project model, but the current hardware layout has only one project execution backend: Direct from the project pool. OTA0 remains reserved for manager update/rollback and must not be shared with project images. The host-only Staged model is retained as a future design reference; a device Staged backend requires a separately allocated execution partition, its own one-shot handoff and recovery proof, and a reviewed partition layout. The Direct selector remains the current feasibility path and is disabled by default. No partition map, Kconfig default, production gate, or device state is changed.
