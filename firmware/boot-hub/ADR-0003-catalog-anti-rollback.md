# ADR-0003: Catalog freshness and anti-rollback boundary

- Status: **Proposed; implementation deliberately blocked pending persistent-storage and threat-model approval**
- Date: 2026-12-29
- Scope: signed catalog freshness, replay resistance and persistence
- Safety: design only. No partition map, NVS contents, eFuse state, trust key or device state is changed.

## 1. Decision

A signed catalog must carry an authenticated, monotonically increasing `catalog_sequence` (unsigned 64-bit integer) in the exact bytes covered by the detached signature. The device must compare this sequence against a durable accepted-sequence record before replacing the in-memory catalog.

A timestamp such as `generated_at` is informational and is not an anti-rollback primitive. Device wall-clock time is not a trusted freshness source on an ATS Mini without a separately established time trust model.

Catalog sequence and package/manager secure-version counters are separate domains. Catalog anti-replay does not prevent an attacker from restoring an older complete flash image.

## 2. Required acceptance protocol

The future coordinator must perform these steps in order:

1. Download bounded catalog bytes and detached signature.
2. Verify the signature over the exact downloaded bytes using the approved catalog trust anchor.
3. Strictly decode the versioned schema and extract `catalog_sequence`.
4. Compute SHA-256 over the exact signed catalog bytes.
5. Read the durable sequence record. A missing, corrupt, ambiguous or unreadable record is a hard failure; it must not be interpreted as sequence zero on a non-factory device.
6. Reject any sequence lower than the accepted sequence.
7. For an equal sequence, accept only if the stored digest exactly matches. This permits safe retry after a power loss between durable sequence commit and in-memory repository replacement, while rejecting same-sequence equivocation.
8. For a greater sequence, atomically persist the new sequence and digest, verify the committed record by reading it back, and only then replace the in-memory repository.
9. If persistence or read-back is uncertain, preserve the current repository and fail closed. Do not retry by lowering the stored sequence.
10. On reboot, the in-memory catalog may be repopulated from a bundled informational seed; the network catalog must be re-verified and must satisfy the durable sequence record before it becomes trusted.

The persistent record should include a format version, sequence, exact catalog digest, CRC/integrity field and redundant commit generation. The storage adapter must use copy-on-write or two independently recoverable records so interruption cannot silently roll back the accepted sequence. Equal-sequence/different-digest input is a security failure.

## 3. Storage constraints discovered in this repository

The current receiver partition layout actively uses its NVS regions. The `settings` partition stores receiver settings, bands, memories and storage metadata. It is not spare space and must not be truncated, reformatted, shared with raw-sector writes or assumed to have free capacity.

The existing boot-control storage decision also establishes that a bootloader-compatible journal needs a separately approved physical layout. Do not reuse the boot-control journal for catalog state: the two records have different owners, lifecycle and recovery semantics.

Therefore:

- Do not silently add catalog keys to the receiver's existing NVS partition.
- Do not introduce a new partition offset or shrink another partition as part of this ADR.
- A dedicated NVS/data partition may be evaluated only as part of an approved partition-table redesign, full backup/migration plan and recovery test.
- If the design requires resistance to full-flash rollback, ordinary NVS persistence is insufficient by itself. Evaluate ESP32-S3 eFuse secure-version/anti-rollback facilities or a suitable hardware monotonic counter, including irreversible provisioning consequences.
- The production threat model must state whether protection is against network replay only, or also against physical restoration of an older flash image.

## 4. Schema and signing migration

The current catalog schema is version 1 and has no authenticated sequence field. A future schema revision must:

- require `catalog_sequence` as a positive integer in the signed root object;
- reject booleans, fractional values, overflow and missing sequence values;
- retain strict root-key and duplicate-key rejection;
- bind the sequence into the exact bytes signed by the offline release signer;
- define a deliberate migration policy for already signed schema-v1 catalogs. Do not silently assign a synthetic sequence to an old signature;
- add signing/verification test vectors and tests for lower sequence, equal sequence/same digest, equal sequence/different digest, greater sequence, corrupt persistent state and interrupted commit recovery.

The schema change, decoder API change, persistent adapter, coordinator policy and test suite must land together. A partial schema-only or coordinator-only implementation is not production anti-rollback.

## 5. Threat-model boundary

A persistent sequence stored only in ordinary rewritable flash prevents routine replay of older signed catalogs while the state remains intact. It does not stop an attacker who can replace or restore the complete flash contents, including the sequence record, unless the record is anchored in a non-rollbackable trust mechanism.

Hardware-backed anti-rollback may involve irreversible eFuse writes and can permanently reject older manager images. It must not be enabled, provisioned or simulated as complete without explicit owner approval, an audited release-version policy, tested recovery images and sacrificial hardware.

## 6. Go / no-go

**GO:** retain signature-before-decode ordering, strict bounded parsing, transactional in-memory replacement, host tests, and the fail-closed production catalog state. Complete the storage and threat-model design before changing the schema/runtime contract.

**NO-GO:** claim anti-rollback is implemented; accept schema-v1 as fresh based on timestamps; use the live receiver NVS partition without approval; mutate eFuses; or enable installable production catalog entries before the signed sequence and durable policy are implemented and tested.

This ADR is a safety boundary, not a substitute for the implementation. The current coordinator does not yet enforce a monotonic catalog sequence.
