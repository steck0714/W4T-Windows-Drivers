@echo off
rem Let the experimental Erista GPU driver (tegragpurender) start.  Without the AllowNativeBoot key the
rem driver refuses to start (Device Manager code 43).  "TegraGpu-Enable.cmd off" removes the key again.
rem If Windows no longer boots afterwards, see README-ja.md (remove the key from a PC).
net session >nul 2>&1 || (echo Run this as administrator. & pause & exit /b 1)
set K=HKLM\SYSTEM\CurrentControlSet\Services\tegragpurender
reg query "%K%" >nul 2>&1 || (echo tegragpurender is not installed yet. Install the driver first. & pause & exit /b 1)
if /i "%~1"=="off" goto :off
reg add "%K%\AllowNativeBoot" /f || goto :fail
echo Enabled. Restart Windows.
pause
exit /b 0
:off
reg delete "%K%\AllowNativeBoot" /f || goto :fail
echo Disabled. Restart Windows.
pause
exit /b 0
:fail
echo Failed.
pause
exit /b 1
