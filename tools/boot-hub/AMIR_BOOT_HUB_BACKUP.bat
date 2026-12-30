@echo off
setlocal
cd /d "%~dp0"

rem Prefer the standalone GUI. No Python installation is required.
if exist "%~dp0AMIR_BOOT_HUB_BACKUP.exe" (
  start "" "%~dp0AMIR_BOOT_HUB_BACKUP.exe"
  exit /b 0
)

rem Developer fallback when running from source.
where python >nul 2>nul
if errorlevel 1 (
  echo Standalone application not found.
  echo Download AMIR_BOOT_HUB_BACKUP.exe from the GitHub Actions artifact.
  echo This source launcher fallback requires Python 3.11+.
  pause
  exit /b 1
)
python -c "import tkinter, serial" >nul 2>nul
if errorlevel 1 (
  echo Required packages are missing. Run: python -m pip install pyserial
  pause
  exit /b 1
)
python boot_hub_backup_gui.py
if errorlevel 1 pause
