@echo off
setlocal
cd /d "%~dp0"
where python >nul 2>nul
if errorlevel 1 (
  echo Python 3 was not found. Install Python 3.11 or newer and retry.
  pause
  exit /b 1
)
python -c "import tkinter" >nul 2>nul
if errorlevel 1 (
  echo Tkinter is missing from this Python installation.
  pause
  exit /b 1
)
python radio_rescue_gui.py
if errorlevel 1 pause
