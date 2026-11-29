@echo off
rem ============================================================================
rem startnet-install.cmd  -  goes into boot.wim as Windows\System32\startnet.cmd
rem
rem 1. starts WinPE (wpeinit)
rem 2. waits for the SD card volumes, looking for a volume that holds WINX_INSTALL_HERE.txt
rem 3. runs Winx-Install.cmd, preferring the copy in <that volume>\winx-install\ so the
rem    scripts and settings can be changed on the card without rebuilding boot.wim
rem 4. leaves you at a command prompt
rem
rem The old USB / controller report is still available as startnet-usbtest.cmd.
rem ============================================================================
title WinX WinPE installer
color 1F
set "WINX_BUILTIN=%SystemRoot%\System32\winx"
set "WINX_VOL="
set "WINX_DATA="

echo Initializing Windows PE...
wpeinit
echo Looking for the card volume that holds WINX_INSTALL_HERE.txt ...

for /l %%T in (1,1,10) do (
    call :scan
    if defined WINX_VOL goto found
    if %%T==1 call :rescan
    if %%T LSS 10 ping -n 4 127.0.0.1 >nul 2>&1
)
echo Marker volume not found. Using the built-in copy with default settings.
echo Create WINX_INSTALL_HERE.txt at the root of the card volume, or assign a letter in the menu.
goto run

:found
echo Found: %WINX_VOL%
if exist "%WINX_VOL%\winx-install\" set "WINX_DATA=%WINX_VOL%\winx-install"

:run
set "WINX_SCRIPT=%WINX_BUILTIN%\Winx-Install.cmd"
if defined WINX_DATA if exist "%WINX_DATA%\Winx-Install.cmd" set "WINX_SCRIPT=%WINX_DATA%\Winx-Install.cmd"
if not exist "%WINX_SCRIPT%" (
    echo Winx-Install.cmd is missing. Dropping to a command prompt.
    goto prompt
)
call "%WINX_SCRIPT%"

:prompt
echo.
echo Type  %WINX_SCRIPT%  to open the installer menu again.
cmd /k
exit /b 0

:scan
for %%D in (D E F G H I J K L M N O P Q R S T U V W Y Z C) do (
    if not defined WINX_VOL if exist "%%D:\WINX_INSTALL_HERE.txt" set "WINX_VOL=%%D:"
)
exit /b 0

:rescan
> "%TEMP%\winx-rescan.txt" echo rescan
diskpart /s "%TEMP%\winx-rescan.txt" >nul 2>&1
exit /b 0
