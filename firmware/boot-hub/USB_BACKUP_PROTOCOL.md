# USB serial backup protocol v1

This document defines the host/device wire contract. The host utility is
implemented in `tools/boot-hub/usb_backup_client.py`; the bounded frame codec
is in `usb_backup_protocol.py`. The ESP-IDF USB Serial/JTAG endpoint is
implemented in `firmware/boot-hub/main/usb_backup_service.cpp`, including
verified project-image export and signed-catalog-bound transactional restore.
The generic ProjectManager Backup/Restore UI remains disconnected by design;
use the host client for this separate project-image transport. Physical USB
transport and interruption recovery are not yet hardware-validated.

## Framing

All integers are unsigned big-endian. Each frame is:

| Field | Bytes | Rule |
|---|---:|---|
| Magic | 4 | ASCII \`ABHU\` |
| Version | 1 | \`1\` |
| Type | 1 | Message type below |
| Sequence | 4 | Starts at zero for each transfer |
| Payload length | 4 | 0-1024 |
| Payload | N | Exact declared length |
| CRC-32 | 4 | IEEE CRC-32 over header and payload |

A receiver must reject unknown versions, lengths above 1024, invalid CRC,
out-of-order sequence values, and truncated frames. Transfer size is bounded
to 6 MiB + 4096 + 12 bytes. The serial link is 115200 baud by default; framing
does not rely on baud rate for integrity.

## Message types

| Type | Direction | Payload |
|---:|---|---|
| 1 GET_BACKUP | Host -> device | Project ID, 2-31 lowercase ASCII bytes |
| 2 BACKUP_INFO | Device -> host | Total envelope length, uint32 |
| 3 BACKUP_DATA | Device -> host | Up to 1024 bytes |
| 4 BACKUP_END | Device -> host | Empty |
| 5 RESTORE_BEGIN | Host -> device | Total envelope length, uint32 |
| 6 RESTORE_DATA | Host -> device | Up to 1024 bytes |
| 7 RESTORE_COMMIT | Host -> device | Empty |
| 8 ACK | Both | Empty; sequence echoes acknowledged frame |
| 9 ERROR | Device -> host | UTF-8 diagnostic, at most 200 bytes |

Backup starts with GET_BACKUP sequence zero. The device replies with
BACKUP_INFO sequence zero, then contiguous BACKUP_DATA frames starting at
sequence one. The host ACKs every data frame. BACKUP_END uses the next sequence
number.

Restore starts with RESTORE_BEGIN sequence zero. Firmware bounds the total
length, parses the AMIRBKP1 metadata, and requires an exact project ID, version,
board, image size and SHA-256 match against the currently trusted signed
catalog. Metadata-bearing data frames are ACKed after bounded frame,
sequence and CRC checks and buffering; this ACK is transport flow control,
not authorization. Once metadata is complete, the device authorizes it against
the current signed catalog before starting the installer. Image data frames
are ACKed only after the installer sink accepts them. RESTORE_COMMIT is ACKed
only after the registry commit is durable. A self-consistent backup envelope
and SHA-256 are corruption checks, not authenticity. The signed catalog is the
authority for image identity and digest.

## Host commands

Install pyserial in the host Python environment:

\`\`\`powershell
python -m pip install pyserial
python tools/boot-hub/usb_backup_client.py --port COM5 backup --project-id radio --output radio.amirbkp
python tools/boot-hub/usb_backup_client.py --port COM5 restore --input radio.amirbkp
\`\`\`

On Linux, use the actual USB CDC device such as \`/dev/ttyACM0\`.

The client validates the exact envelope schema, requested project ID and image
digest before publishing a received backup. It publishes via an atomic
no-overwrite operation, preserving any existing destination, and removes
partial files after transport or validation errors. Before restore, the client
performs the same structural and digest preflight. The device supports both verified export and signed-catalog-bound restore.
Restoring the exact same release that is already installed is rejected without
writing; uninstall that release first if a same-version recovery is required.
Do not connect this client to an arbitrary serial console. The USB Serial/JTAG
binary endpoint is disabled automatically when that interface is configured as
the ESP-IDF console, preventing log/data interleaving.
