# BOOT HUB catalog and package trust model

- Status: **Design requirements; not implemented**
- Date: 2026-12-28
- Scope: catalog metadata, package download, image validation and install eligibility
- Safety: documentation only; no downloader, signature verifier, key material, Kconfig or flash behavior changed

## Current implementation boundary

The current repository contains:
- `boot-hub/catalog.schema.json`: structural JSON constraints, HTTPS URL patterns, image sizes and SHA-256 string shape.
- `boot-hub/catalog.json`: project metadata. Current entries are not marked installable.
- `firmware/boot-hub/main/catalog_repository.*`: in-memory list/detail repository; it does not fetch or authenticate catalog data.
- `tools/boot-hub/verified_package.py`: separate immutable `AuthenticatedPackageManifest` and `VerifiedPackageDescriptor` types with distinct signed-manifest and package-byte receipt scopes, both bound to project, version, board, exact size, digest, image format and manager protocol.
- `tools/boot-hub/project_allocator.py`: host-side planning model. It now requires the immutable descriptor and no longer accepts a caller-provided `signature_verified` Boolean.
- `tools/boot-hub/install_transaction.py`: host-testable state machine. It requires an authenticated manifest receipt before download, stages bytes first, then requires a distinct package-byte verification receipt after download and rejects any mismatch against the signed identity; SHA-256, board and image-header results remain adapter inputs.

There is no production catalog downloader, canonical signed-manifest parser, cryptographic catalog verifier, package signature verifier, or device-side install pipeline in this scope. A Boolean `signature_verified=true` is not cryptographic evidence. The new receipt type reduces accidental Boolean assertions and binds a package identity across planning and transaction state, but its private Python issuance seam is not a cryptographic security boundary. The future device verifier must issue it only after checking the exact staged bytes against an approved trust anchor. SHA-256 in an unsigned catalog provides consistency checking only; it does not establish who published the catalog or hash.

The current catalog must remain informational. Do not treat schema-valid entries, HTTPS URLs, or syntactically valid hashes as authorization to install.

## Required trust chain

The future implementation must establish this chain before an entry becomes installable:

1. **Trust anchor:** a public verification key is embedded in the manager image or provisioned through a separately approved trust process. The corresponding private signing key remains offline and is never stored in the repository, release artifact, device, CI logs or build cache.
2. **Signed catalog envelope:** verify a detached signature over the exact catalog bytes (or a rigorously specified canonical representation). Specify the signature algorithm, key identifier, encoding, domain separation, version and expiry rules. Reject unknown keys, malformed signatures and unsupported algorithms.
3. **Freshness and rollback:** define authenticated catalog sequence/version and expiry semantics. Reject stale catalogs and prevent rollback to an older trusted catalog where the threat model requires it. A device clock that is not trusted cannot be the only freshness control.
4. **Manifest binding:** each installable asset must be bound to project ID, release/version, board variant, image format, exact byte length, SHA-256, minimum manager protocol and any required hardware/partition constraints by the signed catalog or a separately signed per-package manifest.
5. **Transport:** HTTPS is useful transport protection, not publisher authentication. Do not trust redirects to arbitrary hosts. Define an allowlist or signed-origin policy and cap redirect count, download size and timeouts.
6. **Package verification:** stream to a non-executable staging area; enforce the signed byte length; calculate SHA-256 over the received bytes; verify the package's cryptographic signature against the trusted key policy; parse and validate the ESP image header and target chip; verify board/flash compatibility and manager protocol.
7. **Install authorization:** only a verified immutable package descriptor produced by the cryptographic verifier may be passed to the allocator. Do not accept a caller-provided Boolean as proof. Bind the verified descriptor to the exact package bytes (digest, size, project, version, board and format) to prevent substitution between verification and write. The intended order is to authenticate the signed manifest before download, stage bytes in non-executable storage, verify the exact staged bytes, and only then issue the package-byte descriptor used by the allocator and write transaction. The manifest and package receipts have distinct scopes so a manifest receipt cannot be reused as proof that package bytes were checked. The current Python descriptor is a host-side contract and test seam only, not the production cryptographic verifier.
8. **Write and read-back:** only after verification and a valid plan may a future writer stage or write the image. Verify read-back against the same authenticated digest before committing installation metadata or a launch request.
9. **Recovery:** interruption at download, verification, staging, write, read-back or metadata commit must leave the currently bootable manager/recovery path intact. No partial package is eligible for launch.

## Data model changes required before enabling installation

The current schema's `sha256` field is necessary but insufficient. A future schema revision should define, at minimum:
- catalog signature envelope and key identifier;
- monotonic catalog generation and explicit validity policy;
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
- The exact bytes verified must be the exact bytes staged/written.
- A failed or interrupted verification must not advance installation or boot-control state.
- Unknown key, unsupported algorithm, missing signature, expired catalog, stale generation, invalid image header, wrong board or size mismatch fails closed.
- The first manager image and every future manager update need a separately documented trust/bootstrap path. Application signing alone does not authenticate an already compromised bootloader.
- Keep the private signing key offline. CI may request signing through a controlled release process, but must not expose the private key to ordinary build jobs.

## ESP-IDF signed-app verification consideration

ESP-IDF 5.5.6 offers signed-app verification options for ESP32-S3 without enabling hardware Secure Boot. This is a candidate for verifying ESP app images during update/boot, not a complete catalog trust solution. It does not authenticate catalog metadata or establish the first manager image's trust. Its exact Kconfig, boot-time behavior, OTA update behavior, RSA key policy, binary-size cost and OSPI/QSPI compatibility must be validated in isolated builds before any configuration change.

Do not enable these options as part of this document. Do not generate or commit signing keys.

## Acceptance gates

Before any catalog entry can become installable:
1. Approve a threat model and trust-anchor/bootstrap design.
2. Approve algorithms, key rotation/revocation and anti-rollback policy.
3. Specify exact signed bytes/canonicalization and test vectors.
4. Implement a verifier using a maintained cryptographic library already available in the pinned ESP-IDF/toolchain where possible.
5. Add host tests for malformed, altered, truncated, replayed, expired and wrong-key catalogs/manifests.
6. Add device-side tests for size limits, redirect policy, cancellation and power loss at every transaction boundary.
7. Prove verification binds the exact downloaded bytes to the eventual write/read-back.
8. Measure code size, internal RAM, PSRAM, stack, CPU time and boot/update latency on OSPI and QSPI builds.
9. Keep all current catalog records informational until all gates pass.

## Explicit non-goals

This document does not approve:
- a signature algorithm or key;
- key provisioning or rotation;
- catalog schema version 2;
- any Kconfig/security option;
- network downloading or image installation;
- flash writes, partition changes or boot selection changes;
- a PR merge.
