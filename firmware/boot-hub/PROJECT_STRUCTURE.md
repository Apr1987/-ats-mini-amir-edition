# AMIR BOOT HUB: Project Structure

Status: implementation blueprint for the first usable product skeleton.

This document describes the module boundaries and current prototype ownership. Partition-backed project storage, the signed-package download/install path, and the bootloader Direct selector now have device-side implementations. Online installation and project launch remain fail-closed; device backup/restore and physical recovery validation are still unimplemented.

## Product layers

```text
UI / Input
  UiController, UiRuntime, display, encoder, Wi-Fi UI
          |
          v
Application
  ProjectManager, CatalogManager, BackupManager, LaunchCoordinator
          |
          v
Domain contracts
  Project, PackageManifest, InstalledProject, StorageSnapshot,
  OperationResult, compatibility and installability rules
          |
          v
Ports / adapters
  ProjectRepository | CatalogProvider | PackageDownloader
  PackageVerifier  | ProjectInstaller | ExecutionBackend
  BackupProvider   | StorageInspector | BootControlService
          |
          v
Platform
  ESP-IDF, SPI flash, Wi-Fi, ATS Mini display/encoder
```

## Module ownership

| Area | Responsibility | First implementation target |
|---|---|---|
| `ui/` (current files remain in `main/`) | Navigation, rendering, input, status | Existing UI is reused |
| `domain/` | Stable project/package types and rules | Storage-neutral types |
| `catalog/` | Online catalogue and release metadata | Existing `CatalogRepository` plus provider interface |
| `repository/` | Installed project records and storage extents | Existing host prototypes inform the contract |
| `installer/` | Download, verify, allocate, install/update/remove | ESP-IDF HTTPS source, streaming verifier, partition-backed installer and registry; online trust provisioning remains gated |
| `execution/` | Direct/Staged execution selection and handoff | Experimental Direct bootloader selector is present but disabled; no staged OTA0 adapter or enabled project launch |
| `backup/` | Export/import project packages and metadata | Interface first |
| `storage/` | Capacity, used/free space, project placement | ESP-IDF erase-aligned extent allocator, redundant registry banks and read-back image store; physical layout remains unapproved |
| `boot-control/` | Default project and one-shot launch intent | Reuse existing BootControlService and BootControlStore |
| `platform/` | ESP-IDF-specific adapters | Keep hardware code out of domain/application |

## Main user flows

1. **Browse**: CatalogProvider -> CatalogRepository -> catalogue UI.
2. **Inspect**: load package details and board/size compatibility.
3. **Install**: download -> verify -> allocate repository extent -> write package -> register installed project.
4. **Launch**: validate installed record -> choose execution backend -> call BootControlService for the boot intent.
5. **Update**: install a new package version while retaining the existing project record until the new version is accepted.
6. **Remove**: remove the project from the registry and release its repository extent.
7. **Backup/restore**: the interface is defined; device-side media and UI integration remain unimplemented. A host-only archive model exists for contract tests.
8. **Storage**: report physical capacity, reserved space, used space, free space and largest usable extent.\n\n## Install commit and power-loss recovery\n\nThe durable registry is the publication point for an installed image. Image bytes are staged in an allocated extent first; only after verification and flash read-back does the installer publish the new metadata through the alternating CRC-protected registry banks. On startup, the allocator is reconstructed exclusively from the selected valid registry bank. A staged extent absent from that bank is therefore an uncommitted orphan and becomes reusable after restart. During update, the previous image remains registered until the new bank is committed.\n\nIf a registry write or read-back fails, the adapter attempts to erase and verify the inactive bank. If it cannot prove that bank blank, it reports `CommitUncertain`, disables further registry writes for the current boot, and the installer retains both old and staged image extents. The next boot selects the newest valid bank and reconstructs allocation from it. This avoids freeing bytes that a possibly durable registry record may reference. This protocol depends on the two registry banks occupying independent erase regions and does not replace the separate, still-unapproved boot-control journal.\n

## First usable milestone

The first milestone is a navigable product shell with explicit service boundaries and host-testable workflows. Device-side HTTPS download, persistent project-pool storage, and installer adapters exist, but online installation remains gated by production trust provisioning. Backup media and runtime execution handoff remain disabled until their adapters and recovery path are validated.

The UI must never report an operation as successful merely because a command was selected. Until a service is connected, it must report that the operation is unavailable.

## Reuse and scope

- Reuse the current `UiController`, `UiRuntime`, display, encoder, Wi-Fi and catalogue components.
- Keep `BootControlService::requestLaunch` as the single boot-intent entry point.
- Keep AMIR EDITION frozen.
- Do not change the receiver's production partition table or enable physical flash writes as part of this structural milestone.
- Registry-based install/update recovery is implemented and host-tested. Physical power-cut validation, boot-control journal deployment, rollback guarantees and Direct-backend proof remain gated on approved hardware layout and sacrificial-board testing.
