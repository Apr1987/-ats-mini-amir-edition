# USB serial backup protocol v1

This document defines the host/device wire contract. The host utility is
implemented in \`tools/boot-hub/usb_backup_client.py\`; the bounded frame codec
is in \`usb_backup_protocol.py\`. **This is not yet a device feature:** the
ESP-IDF USB Serial/JTAG endpoint, project backup source, temporary restore
sink, and trusted restore commit handler must implement this contract before
the client can work with the radio.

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

Restore starts with RESTORE_BEGIN sequence zero. The device ACKs it, accepts
contiguous RESTORE_DATA frames starting at one and ACKs each, then receives
RESTORE_COMMIT with the next sequence number. The device must stage the full
envelope away from the active project, validate its bounded envelope and
metadata, re-authenticate the exact image with the trusted package verifier,
and use the existing transactional installer. It must ACK RESTORE_COMMIT only
after durable registry commit and read-back verification. Any failure must
discard the staging object and preserve the previously installed project.

## Host commands

Install pyserial in the host Python environment:

\`\`\`powershell
python -m pip install pyserial
python tools/boot-hub/usb_backup_client.py --port COM5 backup --project-id radio --output radio.amirbkp
python tools/boot-hub/usb_backup_client.py --port COM5 restore --input radio.amirbkp
\`\`\`

On Linux, use the actual USB CDC device such as \`/dev/ttyACM0\`.

The client validates the exact envelope schema and image digest before publishing a
received backup. It publishes via an atomic no-overwrite operation, preserving any
existing destination, and removes partial files after transport or validation
errors. Before restore, the client performs the same structural and digest
preflight. This is corruption detection, not authenticity: only the device's
trusted catalog/package verifier may authorize installation. Restore sends bytes
only; the device remains responsible for authentication and transactional
installation.
Do not connect this client to an arbitrary serial console. A matching,
explicitly enabled device protocol implementation is required.
