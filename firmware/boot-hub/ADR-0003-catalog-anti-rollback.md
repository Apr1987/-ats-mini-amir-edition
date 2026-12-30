# ADR-0003: Catalog freshness and anti-rollback boundary

- Status: **Implemented for signed network-catalog replay within the NVS trust domain; hardware rollback remains out of scope**
- Date: 2026-12-29
- Scope: authenticated catalog sequence, durable persistence and recovery
- Safety: no partition offsets, sizes, receiver settings, eFuses or bootloader state are modified.

## 1. Authenticated sequence format

Schema version 2 adds root field `catalog_sequence`, encoded as a canonical decimal string. This avoids IEEE-754 precision loss for uint64 values. The bundled offline information catalog uses sequence `"0"`; it is never accepted by the network refresh coordinator. The offline release signer refuses sequence zero and schema-v1 catalogs.

The sequence is covered by the detached signature because the verifier authenticates the exact downloaded bytes. Timestamps remain informational and are not freshness controls.

## 2. Runtime acceptance protocol

1. Download bounded document and detached signature.
2. Verify signature over exact bytes and calculate SHA-256 of those same bytes.
3. Strictly decode schema v2, including canonical uint64 sequence parsing.
4. Validate the entire decoded repository document.
5. Ask the persistent sequence store to accept the pair (sequence, exact-document SHA-256).
6. Reject lower sequence values and same-sequence/different-digest equivocation.
7. Treat same-sequence/same-digest as an idempotent retry.
8. Persist and commit a higher sequence, then read it back and compare the complete record.
9. Only after durable acceptance replace the in-memory catalog.
10. Any missing/corrupt/unavailable store fails closed for network catalog refresh; the bundled information-only catalog remains available.

This ordering means a power interruption after sequence commit but before in-memory publication is recoverable: the exact same signed document is accepted idempotently on retry.

## 3. Persistent adapter and partition boundary

The ESP-IDF adapter uses the explicitly labelled standard `nvs` partition and namespace `amir_catalog`. It validates the partition label, NVS subtype and minimum 20 KiB size. Its single versioned blob contains magic, record version, uint64 sequence, 32-byte document digest and CRC32. NVS commit is followed by read-back comparison.

The adapter never erases or formats NVS on errors. It never writes the separate `settings` partition used by receiver settings/memories, and it does not share the `bootctl` journal. NVS initialization failure, no-free-pages, unsupported version, malformed blob or CRC mismatch leaves online refresh fail-closed.

The current and candidate BOOT HUB partition tables both define the `nvs` label separately from `settings`. This implementation does not change either partition table. NVS is also used by ESP-IDF system services; the catalog record is isolated in its own namespace.

## 4. Threat-model boundary

This implementation provides persistent replay resistance for signed network catalogs while the accepted NVS state remains intact. It does **not** prevent an attacker from restoring an older complete flash image, erasing NVS, or replacing the trust root. It is not a hardware monotonic counter.

Protection against full-flash rollback requires an explicitly approved secure-version/eFuse policy or external monotonic trust anchor, irreversible provisioning review, tested recovery images and sacrificial hardware. No eFuse is read-modified or burned by this implementation.

## 5. Migration and release signing

Schema v1 signed catalogs are rejected by the v2 decoder. A production release must be regenerated and signed offline with a positive sequence greater than the device's accepted value. The repository seed is schema v2 sequence zero and is informational only. The production private key is not generated, embedded or provisioned by this work.

## 6. Go / no-go

**GO:** use schema-v2 sequence, exact-byte signature digest, dedicated NVS namespace, monotonic acceptance, read-back verification and fail-closed behavior.

**NO-GO:** erase NVS automatically, write to `settings`, reuse the boot-control journal, treat timestamps as anti-rollback, accept sequence zero online, or claim protection against complete flash restoration.

Physical power-cut testing and confirmation of the exact target partition table remain mandatory before deployment.
