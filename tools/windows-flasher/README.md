# AMIR BOOT HUB Windows Flasher / Recovery

Initial CLI foundation for Windows 10/11. This first increment provides device identification, complete flash backup, backup verification, and exact-device full restore through the ESP32-S3 ROM serial downloader.

## Install

1. Install Python 3.12 or newer.
2. Open PowerShell in this folder.
3. Run:

```powershell
py -m venv .venv
.\.venv\Scripts\Activate.ps1
python -m pip install -r requirements.txt
```

## Commands

Detect the connected ESP32-S3:

```powershell
python amir_boot_tool.py detect --port COM5
```

Create a full-flash backup. Choose the board memory profile explicitly:

```powershell
python amir_boot_tool.py backup --port COM5 --profile ospi --output .\backups\ats-mini-v4.bin
```

Verify a saved backup:

```powershell
python amir_boot_tool.py verify --manifest .\backups\ats-mini-v4.bin.json
```

Restore a backup to the exact same device. The required confirmation includes the device MAC:

```powershell
python amir_boot_tool.py restore --port COM5 --manifest .\backups\ats-mini-v4.bin.json --confirm "RESTORE aa:bb:cc:dd:ee:ff"
```

Replace the example MAC with the value reported by the tool.

## Safety status

- This increment does not install a new bootloader or partition table.
- It does not erase the chip automatically.
- Restore is blocked unless chip family, MAC, flash capacity, backup length, and SHA-256 all match.
- Keep backup files private. They may contain Wi-Fi credentials, settings, and device-specific data.
- Enter the ESP32-S3 ROM download mode before connecting if automatic USB reset is unavailable.
- The CLI has not yet been validated on a physical ATS Mini V4. Treat it as development software until hardware tests are complete.

The restore command is deliberately disabled unless --experimental-enable-restore is supplied. It is development-only and has not been validated on physical ATS Mini V4 hardware. Do not use it on your daily receiver. The graphical Windows interface and signed boot-bundle flashing will be added after this read/backup/restore foundation is reviewed and tested.
