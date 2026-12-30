# AMIR RADIO RESCUE for Windows

Portable x64 desktop utility for ATS Mini V4. The Windows build is produced by
GitHub Actions using PyInstaller and includes the Python runtime, esptool,
pyserial, CustomTkinter and the separate rescue engine. Python does not need
to be installed on the target PC.

## Build and download

The workflow `.github/workflows/build-radio-rescue-windows.yml` builds the
portable package on Windows, runs the host regression suite and packaged
executable smoke tests, then publishes the package as a workflow artifact.
Download the artifact from the successful Actions run, extract it **once**,
open the `AMIR_RADIO_RESCUE` folder and run `AMIR_RADIO_RESCUE.exe`.
The folder also includes the command-line rescue engine, bundled esptool,
and `SHA256SUMS.txt` for executable integrity checks.

## USB drivers

The Driver Center currently identifies common USB-to-UART families and links
to official vendor sources:
- Silicon Labs CP210x: https://www.silabs.com/software-and-tools/usb-to-uart-bridge-vcp-drivers
- WCH CH340/CH341: https://www.wch-ic.com/downloads/CH341SER_EXE.html
- FTDI VCP: https://ftdichip.com/drivers/vcp-drivers/

The current package does **not** embed vendor driver installers. Bundling and
silently installing third-party kernel drivers without validating the exact
package, redistribution terms, architecture, signature and hardware IDs would
be unsafe. A later driver pack can be added once official redistributable
signed packages are verified. Windows may require administrator approval.

## Operations and safety

- Read-only ESP32-S3 Flash identification.
- Full 16 MiB Flash backup, SHA-256 manifest verification, and binding to the ESP32-S3 MAC address.
- Destructive full Flash restore only after explicit confirmation, exact Flash-capacity match, valid manifest/hash, and matching ESP32-S3 MAC address.
- BOOT HUB installation remains disabled until its partition map and
  recovery-capable release are validated.
- No eFuse operation is implemented. Backup manifest schema 2 binds each image to the ESP32-S3 MAC; older schema-1 backups without a device identity are deliberately rejected for restore by this version.
