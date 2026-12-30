@echo off
setlocal
cd /d "%~dp0"
where python >nul 2>nul
if errorlevel 1 (
  echo Python 3 was not found. Install Python 3.11 or newer and retry.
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
