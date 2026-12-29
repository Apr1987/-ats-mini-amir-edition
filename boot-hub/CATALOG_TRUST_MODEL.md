# BOOT HUB catalog and package trust model

- Status: **Partially implemented; production trust and installation remain disabled**
- Date: 2026-12-29
- Scope: catalog metadata, package download, image validation and install eligibility
- Safety: catalog refresh is wired but fails closed until an approved HTTPS endpoint and out-of-band public key are provisioned. No device flash operation or partition migration is authorized.

## Current implementation boundary

The current repository contains:
- `boot-hub/catalog.schema.json`: structural JSON constraints, HTTPS URL patterns, image sizes and SHA-256 string shape.
- `boot-hub/catalog.json`: project metadata. Current entries are not marked installable.
- `firmware/boot-hub/main/esp_idf_catalog_document_transport.*`: bounded asynchronous HTTPS fetch of the catalog and detached `.sig` file, using the ESP-IDF certificate bundle and rejecting redirects.
- `firmware/boot-hub/main/esp_idf_catalog_document_decoder.*`: bounded JSON decoder with schema/key/depth/duplicate-key checks, board-asset selection and repository validation.
- `MbedTlsCatalogSignatureVerifier` in `firmware/boot-hub/main/esp_idf_catalog_document_decoder.*`: MbedTLS detached-signature verification using a caller-supplied PEM public key. The current policy accepts RSA keys of at least 3072 bits only; ECDSA and smaller RSA keys are rejected. No production trust key, signing format test vectors, key rotation policy or release signing process is provisioned.
- `firmware/boot-hub/main/catalog_refresh_coordinator.*` and `catalog_refresh_source_adapter.hpp`: signature-before-decode ordering, authenticated sequence checks, persistent anti-replay acceptance and transactional repository replacement.
- `firmware/boot-hub/main/esp_idf_catalog_sequence_store.*`: a versioned sequence+document-digest record in the isolated `amir_catalog` namespace of the explicitly labelled `nvs` partition. It rejects lower sequences, same-sequence/different-digest documents, corrupt state and storage failures; it never erases NVS or writes the separate `settings` partition.
- `firmware/boot-hub/main/app_main.cpp`: refresh state machine is connected to the runtime; it stays disabled unless both Kconfig values are supplied.
- `CatalogProjectProvider::listEntries()` and `ProjectManagerUiCommandHandler`: expose installable, informational and USB-only catalog entries to the UI. The install API remains restricted to validated, board-compatible installable manifests.
- `firmware/boot-hub/main/esp_idf_package_image_verifier.*`: verifies the exact downloaded image bytes against the SHA-256 value carried by the authenticated catalog. This is integrity verification, not a second independent package-signature scheme.
- `tools/boot-hub/verified_package.py`: separate immutable `AuthenticatedPackageManifest` and `VerifiedPackageDescriptor` types with distinct signed-manifest and package-byte receipt scopes, both bound to project, version, board, exact size, digest, image format and manager protocol.
- `tools/boot-hub/project_allocator.py`: host-side planning model. It requires the immutable descriptor and does not accept a caller-provided `signature_verified` Boolean.
- `tools/boot-hub/install_transaction.py`: host-testable transaction state machine with separate authenticated-manifest and package-byte verification receipts.

The catalog transport, detached-signature verifier, bounded HTTPS package source, streaming repository installer, persistent project-pool writer/registry, and bootloader project-image selector are present in the device code. Network catalog replay protection is implemented for the dedicated NVS trust domain; it does not prevent full-flash restoration or NVS erasure. The install flow is nevertheless not operationally trusted until an approved public key, catalog URL and positive-sequence signed release are provisioned. The bootloader selector is not enabled as a supported product launch path, and the manager runtime deliberately keeps project execution unavailable. Device backup/restore and persistent credential storage are also not implemented. The Python backup/restore module is a host-only archive model and must not be presented as a device capability. The public key must never be invented for convenience or replaced by an untrusted key. SHA-256 provides publisher authenticity only when the exact catalog bytes containing that digest have passed detached-signature verification against an approved trust anchor.

The current catalog must remain informational. Do not treat schema-valid entries, HTTPS URLs, or syntactically valid hashes as authorization to install.

## Required trust chain

The future implementation must establish this chain before an entry becomes installable:

1. **Trust anchor:** a public verification key is embedded in the manager image or provisioned through a separately approved trust process. The corresponding private signing key remains offline and is never stored in the repository, release artifact, device, CI logs or build cache.
2. **Signed catalog envelope:** verify a detached signature over the exact catalog bytes (or a rigorously specified canonical representation). Specify the signature algorithm, key identifier, encoding, domain separation, version and expiry rules. Reject unknown keys, malformed signatures and unsupported algorithms.
3. **Freshness and rollback:** schema v2 now authenticates a canonical uint64 catalog sequence as part of the exact signed bytes. The coordinator persists the highest accepted sequence and exact-document digest in the isolated NVS namespace, rejects lower sequences and same-sequence equivocation, and fails closed if state is corrupt or unavailable. Sequence zero is reserved for the unsigned bundled information catalog. This prevents network replay while NVS state remains intact; expiry semantics and protection against complete flash/NVS rollback still require an approved threat model and hardware-backed policy. A device clock that is not trusted cannot be the only freshness control.
4. **Manifest binding:** each installable asset must be bound to project ID, release/version, board variant, image format, exact byte length, SHA-256, minimum manager protocol and any required hardware/partition constraints by the signed catalog or a separately signed per-package manifest.
5. **Transport:** HTTPS is useful transport protection, not publisher authentication. Do not trust redirects to arbitrary hosts. Define an allowlist or signed-origin policy and cap redirect count, download size and timeouts.
6. **Package verification:** stream to a non-executable staging area; enforce the signed byte length; calculate SHA-256 over the received bytes; verify the package's cryptographic signature against the trusted key policy; parse and validate the ESP image header and target chip; verify board/flash compatibility and manager protocol.
7. **Install authorization:** only a verified immutable package descriptor produced by the cryptographic verifier may be passed to the allocator. Do not accept a caller-provided Boolean as proof. Bind the verified descriptor to the exact package bytes (digest, size, project, version, board and format) to prevent substitution between verification and write. The intended order is to authenticate the signed manifest before download, stage bytes in non-executable storage, verify the exact staged bytes, and only then issue the package-byte descriptor used by the allocator and write transaction. The manifest and package receipts have distinct scopes so a manifest receipt cannot be reused as proof that package bytes were checked. The current Python descriptor is a host-side contract and test seam only, not the production cryptographic verifier.
8. **Write and read-back:** only after verification and a valid plan may a future writer stage or write the image. Verify read-back against the same authenticated digest before committing installation metadata or a launch request. For Alternative B, this is a two-boundary rule: verify the stored data-pool extent, copy it into OTA0, then independently verify the final OTA0 extent (including signature, exact image length and digest) before committing REQUESTED. A successful verification of the source extent does not prove that the later copy into OTA0 is intact.
9. **Recovery:** interruption at download, verification, staging, write, read-back or metadata commit must leave the currently bootable manager/recovery path intact. No partial package is eligible for launch.

## Data model changes required before enabling installation

Schema v2 now defines `catalog_sequence` as a canonical decimal string representing uint64, authenticated by the detached signature. The `sha256` asset field remains necessary but insufficient. Before installation is enabled, the trust model still needs, at minimum:
- catalog signature envelope and key identifier;
- explicit expiry/validity policy and hardware-backed full-flash rollback policy where required;
- exact package identity and signed manifest format;
- supported chip target and board/flash profile;
- image type and partition/staging requirements;
- minimum and maximum manager protocol;
- release version and anti-rollback policy;
- package signature algorithm and signature reference or signed manifest;
- strict URL/redirect policy.

Do not add decorative `signature_verified` metadata to the catalog. Verification status is runtime evidence created by the verifier, not a publisher-supplied claim.

## Security invariants

- A network-provided catalog can never install software merely because it parses.
- A matching SHA-256 from an unauthenticated catalog is not sufficient.
- A project ID or version string is never a cryptographic identity.
- No package may be written to an executable partition before all required checks pass.
- The exact bytes verified must be the exact bytes staged/written. In the data-pool-to-OTA0 flow, both the source extent and final OTA0 contents must be checked; no launch request may rely solely on verification performed before the copy.
- A failed or interrupted verification must not advance installation or boot-control state.
- Unknown key, unsupported algorithm, missing signature, expired catalog, stale generation, invalid image header, wrong board or size mismatch fails closed.
- The first manager image and every future manager update need a separately documented trust/bootstrap path. Application signing alone does not authenticate an already compromised bootloader.
- Keep the private signing key offline. CI may request signing through a controlled release process, but must not expose the private key to ordinary build jobs.

## ESP-IDF 5.5.6 signed-image verification findings

Source inspection of the exact ESP-IDF **v5.5.6** tag established a useful, narrower integration path:

- The public `esp_image_verify()` API accepts `esp_partition_pos_t { offset, size }` from `esp_flash_partitions.h`, not an `esp_partition_t` object. The image parser reads from that flash extent and checks the ESP image structure, segments, checksum/hash and, when configured, the signature. The API itself does not require the extent to be an OTA app partition.
- In application builds, signature checking is gated by `CONFIG_SECURE_SIGNED_ON_UPDATE`. The no-hardware-Secure-Boot option `CONFIG_SECURE_SIGNED_ON_UPDATE_NO_SECURE_BOOT`, together with `CONFIG_SECURE_SIGNED_APPS_NO_SECURE_BOOT` and the ESP32-S3-supported RSA scheme, is the candidate configuration documented for signed app verification.
- In this no-hardware-Secure-Boot mode, the v5.5.6 application verifier obtains its trusted public-key digest from the **currently running signed application** (`esp_secure_boot_get_signature_blocks_for_running_app()`), rather than from eFuse. This gives a software trust chain rooted in the running manager image: project images must be signed by the manager's trusted signing key. It is not hardware Secure Boot, does not prevent physical replacement of the manager/boot chain, and makes the first manager image/bootstrap path security-critical.
- `esp_ota_begin()` is still restricted to OTA app partitions. It cannot be used to download directly into a data-pool partition. A data-pool design would need a separate bounded raw-partition staging writer, followed by `esp_image_verify()` over the staged extent; only after successful verification would the selected image be copied/staged into the sole OTA0 using the OTA APIs.
- The app-image signature authenticates the signed image bytes, not a detached catalog or arbitrary JSON metadata. The catalog/project/version/board identity still needs authenticated binding to the image, for example through a defined signed manifest whose fields are checked against metadata embedded in the signed image. That binding is not implemented.
- Do not assume the later `CONFIG_APP_UPDATE_SECURE_SIGNED_DATA_PARTITION` facility exists in the pinned v5.5.6 toolchain. The newer documentation describes signed data-partition image support, but it is not the selected path here; the candidate is a signed **ESP app image** stored as bytes in a data extent.

Pinned v5.5.6 source reviewed:
- [esp_image_format.h](https://github.com/espressif/esp-idf/blob/v5.5.6/components/bootloader_support/include/esp_image_format.h) for `esp_image_verify()` and `esp_partition_pos_t` API types.
- [esp_image_format.c](https://github.com/espressif/esp-idf/blob/v5.5.6/components/bootloader_support/src/esp_image_format.c) for the application-side signature-check gate and image verification path.
- [secure_boot_signatures_app.c](https://github.com/espressif/esp-idf/blob/v5.5.6/components/bootloader_support/src/secure_boot_v2/secure_boot_signatures_app.c) for the no-hardware-Secure-Boot trusted digest lookup from the running app.
- [esp_ota_ops.c](https://github.com/espressif/esp-idf/blob/v5.5.6/components/app_update/esp_ota_ops.c) for the OTA app-partition restriction on `esp_ota_begin()`.

This makes Alternative B technically more promising, but does not yet prove the data-pool implementation. A CI-only prototype should verify an image from a bounded data extent for both OSPI and QSPI, test wrong-key/tampered/truncated images, measure code/stack/RAM/time impact, and verify that the image length returned by the parser matches the signed package extent. The prototype must not change production Kconfig, partition tables, boot selection or physical devices.

Do not enable these options in production profiles as part of this document. Do not generate or commit signing keys.

## Acceptance gates

Before any catalog entry can become installable:
1. Approve a threat model and trust-anchor/bootstrap design.
2. Approve algorithms, key rotation/revocation and anti-rollback policy.
3. Specify exact signed bytes/canonicalization and test vectors.
4. Implement a verifier using a maintained cryptographic library already available in the pinned ESP-IDF/toolchain where possible.
5. Add host tests for malformed, altered, truncated, replayed, expired and wrong-key catalogs/manifests.
6. Add device-side tests for size limits, redirect policy, cancellation and power loss at every transaction boundary.
7. Prove verification binds the exact downloaded bytes to the data-pool commit and independently to the final OTA0 contents after staging; inject corruption between each boundary.
8. Measure code size, internal RAM, PSRAM, stack, CPU time and boot/update latency on OSPI and QSPI builds.
9. Keep all current catalog records informational until all gates pass.

## Explicit non-goals

This document does not approve:
- a signature algorithm or key;
- key provisioning or rotation;
- a further catalog schema migration beyond the implemented schema-v2 sequence field;
- any Kconfig/security option;
- network downloading or image installation;
- flash writes, partition changes or boot selection changes;
- a PR merge.


## Offline release-signing workflow

The firmware's detached-signature verifier accepts an ASN.1/DER signature over the exact catalog bytes, using SHA-256 with RSA-3072 or stronger. ECDSA is not accepted by the current policy. The host utility `tools/boot-hub/sign_catalog.py` supports offline RSA-3072 key generation, detached signing, and signature verification through OpenSSL. Signing now accepts only schema-v2 catalogs with a positive canonical uint64 `catalog_sequence`; the bundled seed at sequence zero cannot be signed as a release. It refuses to overwrite an existing private key, public key, or signature file.

Example release sequence:

```powershell
python tools/boot-hub/sign_catalog.py keygen --private-key .\release-private.pem --public-key .\catalog-public.pem
python tools/boot-hub/sign_catalog.py sign --private-key .\release-private.pem --catalog .\catalog.json --signature .\catalog.json.sig
python tools/boot-hub/sign_catalog.py verify --public-key .\catalog-public.pem --catalog .\catalog.json --signature .\catalog.json.sig
```

The private key must remain offline and must never enter source control or firmware. Provision only the public PEM and HTTPS catalog URL through a reviewed release process. The script establishes the tooling path, not a production trust root: no organization-owned key has been generated or approved here. Key rotation governance and hardware-backed protection against full-flash rollback remain release requirements. The online catalog therefore remains disabled until those release controls are deliberately provisioned.

The device-side verifier accepts RSA keys of at least 3072 bits only and verifies detached SHA-256 signatures. ECDSA and undersized RSA keys are rejected even if Mbed TLS can parse them. This matches the offline signing utility's key policy.


## Project-image execution gate

The experimental Direct project-pool selector is compiled behind an additional explicit `CONFIG_AMIR_BOOT_HUB_DIRECT_EXECUTION` opt-in, which defaults to disabled, and also requires all of the following ESP-IDF options: `CONFIG_SECURE_SIGNED_APPS_NO_SECURE_BOOT`, `CONFIG_SECURE_SIGNED_APPS_RSA_SCHEME`, `CONFIG_SECURE_SIGNED_ON_UPDATE_NO_SECURE_BOOT`, and `CONFIG_SECURE_SIGNED_ON_BOOT_NO_SECURE_BOOT`. The update-time check is required for `esp_image_verify()` to authenticate the image, and the boot-time check is required before execution. If any option is absent, the selector returns to the BOOT HUB manager without attempting project execution. This experimental Direct path is not the selected Staged architecture and must remain disabled.

This is software signed-app verification, not hardware Secure Boot. It protects against network-originated unsigned or wrongly signed images, but does not protect against an attacker with physical write access to flash or a modified bootloader. The project-image signing key is a separate trust domain from the catalog detached-signature key. Never reuse the catalog key as the ESP app-signing key. The build profiles leave Direct execution disabled and do not contain a production app-signing key, so project execution remains intentionally disabled. The selected Staged backend still lacks a device-side OTA0 adapter and an approved deployed partition/journal layout.
