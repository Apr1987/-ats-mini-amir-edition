# Direct project execution: source-verified trust chain

Status: source-level review complete for the pinned ESP-IDF v5.5.6 implementation; hardware and production-key validation remain open. This document does not authorize enabling Direct execution or flashing a device.

## Verification chain

The custom selector in `bootloader_components/amir_boot_hooks/project_boot_selector.c` does not treat the registry digest as an authenticity signature. It applies two distinct checks:

1. It selects a valid registry bank, checks the bank CRC, validates the requested project record, board mask, state, extent bounds and the registry-bound SHA-256 string.
2. It calls `esp_image_verify(ESP_IMAGE_VERIFY_SILENT, ...)` against the exact project image extent and requires `image_metadata.image_len == image.size`.
3. It independently hashes the exact stored image bytes with `bootloader_common_get_sha256_of_partition(..., PART_TYPE_DATA, ...)` and compares that digest with the registry record.
4. Only after both checks pass does it commit the RUNNING journal record to the alternate journal sector and read it back.
5. It hands the extent to `bootloader_utility_load_boot_image(&state, TEST_APP_INDEX)`. In ESP-IDF v5.5.6, the TEST_APP_INDEX path calls `try_load_partition()`, which calls `bootloader_load_image()`, then transfers the verified metadata to the bootloader's internal image loader. This repeats image verification immediately before loading the image into memory. The ESP-IDF helper is non-returning on both success and failure: if this second validation/load attempt fails, it calls `bootloader_reset()` rather than returning to the selector's manager fallback in the same boot.

## Why the RSA gate matters

The pinned ESP-IDF v5.5.6 `esp_image_format.c` selects signature checking at compile time for bootloader builds when `CONFIG_SECURE_SIGNED_ON_BOOT` is enabled. In that case, `image_load()` verifies the appended secure-boot signature using the configured secure signed-app scheme. The same source documents that `esp_image_verify()` checks the signature when signature verification is enabled.

Therefore the selector's call to `esp_image_verify()` is a real signed-image verification step only when the bootloader itself was built with the intended signed-on-boot policy and trusted RSA public-key configuration. The subsequent `bootloader_load_image()` repeats that bootloader-side validation during the actual load. A registry SHA-256 alone is only an integrity/binding check and is not a substitute for the RSA signature.

The selector additionally requires the Direct Kconfig opt-in and compile-time signed-app RSA, signed-on-boot and signed-on-update gates before it reads the project registry or writes the journal. The normal profiles and CI compile-only profile remain closed unless all required gates are present.

## Failure and recovery behavior

- Invalid registry, unsupported board, malformed extent, image verification failure, digest mismatch, or journal write/readback failure prevents the project handoff.
- The journal update uses the inactive erase sector; the prior valid record is retained until the new RUNNING record has been written and read back.
- The stock manager partition selection path remains the fallback when the project request is not accepted.
- The journal is committed to `RUNNING` before entering the ESP-IDF TEST_APP_INDEX helper. If its second validation/load attempt fails and the helper resets the chip, the next boot sees `RUNNING`, does not retry the project request, and selects the BOOT HUB manager. This is a reset-mediated fallback, not an in-call return to the manager selector.
- The manager reconciles a leftover REQUESTED or RUNNING journal record on startup. A watchdog/panic reset can contribute to the project fault counter; ordinary power-on/software reset is not classified as a watchdog/panic fault by the current policy.

## Still required before enabling or deploying

- Inspect the generated bootloader `sdkconfig` from the exact production build and prove that the expected signed-on-boot and RSA options are active. A compile-only build with those gates closed is not this proof.
- Provision and protect the real signing trust root through the approved production key-management process. Never commit or transmit private signing keys.
- Verify that the production signed application image format, key digest and signature are accepted by the exact ESP-IDF bootloader build.
- Confirm the actual board revision, flash wiring/capacity, candidate partition map and journal/pool offsets.
- Perform controlled physical tests for valid signature, invalid signature, digest mismatch, interrupted journal erase/write, reset during handoff, failed project startup, and return to manager using a recoverable test board and a verified full-flash backup.

Until these checks are complete, Direct execution remains a prototype and must remain disabled in production profiles. The current CI result proves compilation and host tests, not hardware behavior or production trust provisioning.
