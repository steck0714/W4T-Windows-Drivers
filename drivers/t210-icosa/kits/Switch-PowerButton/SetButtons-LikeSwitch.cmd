@echo off
rem Short press = sleep, 3 s hold = shut down. Run once per Windows install.
net session >nul 2>&1
if errorlevel 1 (
  powershell -NoProfile -ExecutionPolicy Bypass -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
  exit /b
)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0PowerButton.ps1" -Mode SetAction -Action Switch
pause
