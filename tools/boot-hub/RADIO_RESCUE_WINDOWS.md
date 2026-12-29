# AMIR RADIO RESCUE for Windows

AMIR RADIO RESCUE is the Windows-side service utility for ATS Mini V4. It is
separate from the on-device BOOT HUB firmware.

## Current capabilities

- Detect available COM ports in the GUI (requires pyserial).
- Read-only ESP32-S3 Flash identification through esptool.
- Full 16 MiB Flash dump from address zero.
- Exact-length and SHA-256 verification.
- Sidecar JSON manifest bound to the image filename, chip family, capacity,
  timestamp and digest.
- Full 16 MiB restore from a verified image, with an explicit destructive
  confirmation in the GUI and a mandatory CLI confirmation flag.
- Refuses to overwrite existing backup files.
- Refuses backup/restore if the detected physical Flash capacity is not 16 MiB.

## Install and launch

Install Python 3.11 or newer. Open PowerShell in this directory and run:

\`\`\`powershell
python -m pip install -r requirements-rescue.txt
.\AMIR_RADIO_RESCUE.bat
\`\`\`

The GUI is \`radio_rescue_gui.py\`. The command-line core is \`radio_rescue.py\`.

## First hardware session: safe sequence

1. Connect the radio directly to the PC with a known-good USB data cable.
2. Close serial monitors and other programs that may own the COM port.
3. Launch the GUI and select the radio's COM port.
4. Run **Read-only diagnostics**. It must identify ESP32-S3 and exactly 16 MiB
   of Flash before any backup or restore is permitted.
5. Run **Full backup (16 MiB)** and save the \`.bin\` image. The matching
   \`.bin.json\` manifest is created beside it.
6. Run **Verify backup** and confirm the SHA-256 check passes.
7. Copy both files to a second storage location before attempting any write.

The full backup includes the bootloader, partition table, OTA metadata,
applications, NVS, LittleFS, settings and the upper 8 MiB region. It is a raw
physical Flash image, not merely a firmware application backup.

## Full Flash recovery

Restore writes the selected image from address \`0x0\` through the full 16 MiB
Flash range. It overwrites all existing content. Use only a verified backup
made from this same physical radio, or a separately validated image explicitly
prepared for this exact board and memory layout.

The GUI asks for confirmation. The CLI additionally requires:

\`\`\`powershell
python radio_rescue.py --port COM3 restore --image .\ats-mini-v4-full-backup.bin --confirm-full-flash-restore
\`\`\`

Do not restore an image from another ATS Mini or another board revision. Do not
interrupt power or disconnect USB during a restore. After completion, power
cycle the radio and run diagnostics again.

## BOOT HUB installation status

The **Install BOOT HUB** action is intentionally blocked in this release. The
current receiver partition table has \`app0\` and \`app1\` but no dedicated
\`bootctl\` or \`project_pool\`; the candidate BOOT HUB partition maps are not
approved production layouts. The current BOOT HUB build is a bring-up shell,
not a recovery-capable production installer package. Installing it by
overwriting \`app0\`, changing OTA metadata, or migrating the partition table
would put the only known-good receiver at unnecessary risk.

The tool therefore does not offer a misleading "install" button that writes
an unapproved layout. Before enabling installation, the project must produce
a release package with an exact partition map, image-size checks, boot
selection/rollback design, and a tested recovery route using this utility.

## Important boundaries

- No eFuse is burned or changed by this utility.
- \`diagnose\`, \`backup\`, and \`verify\` do not write to radio Flash.
- \`restore\` is destructive and writes the full Flash image.
- This tool has not yet been used for a physical restore test. A successful
  host-side test is not evidence that recovery has been proven on hardware.
- The current backup's partition map ends at 8 MiB even though the physical
  Flash is 16 MiB. Preserve the existing map; capacity alone does not authorize
  partition migration.
