@echo off
rem Collect boot logs from the Windows on the SD card (default E:). Run as administrator.
rem   Collect-SwitchSD.cmd        -^> E:
setlocal
set "WIN=%~1"
if "%WIN%"=="" set "WIN=E:"
net session >nul 2>&1
if errorlevel 1 (echo Run this as administrator. & pause & exit /b 1)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Collect-SwitchSD.ps1" -Windows %WIN%
pause
