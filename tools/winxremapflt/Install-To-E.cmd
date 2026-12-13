@echo off
rem Put WinxRemapFlt into the Windows on the SD card (default E:). Run as administrator.
rem   Install-To-E.cmd          -> E:
rem   Install-To-E.cmd F:       -> F:
setlocal
set "WIN=%~1"
if "%WIN%"=="" set "WIN=E:"
net session >nul 2>&1
if errorlevel 1 (echo Run this as administrator. & pause & exit /b 1)
if not exist "%~dp0WinxRemapFlt.sys" (echo Put WinxRemapFlt.sys next to this file. & pause & exit /b 1)
if not exist "%WIN%\Windows\System32\config\SYSTEM" (echo No Windows found on %WIN% & pause & exit /b 1)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Install-WinxRemapFlt.ps1" -Windows %WIN%
if errorlevel 1 (echo FAILED. Nothing else was changed by this script. & pause & exit /b 1)
pause
