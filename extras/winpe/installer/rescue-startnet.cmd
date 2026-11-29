@echo off
rem ============================================================================
rem rescue-startnet.cmd  -  goes into rescue.wim as Windows\System32\startnet.cmd
rem 1. wpeinit
rem 2. waits for the volume that holds SwitchRescue\RESCUE.ID
rem 3. runs Rescue-Menu.cmd /auto : diagnosis first, then the repair menu
rem Screen text is plain ASCII: a stock WinPE console cannot show Japanese.
rem ============================================================================
title WinX Rescue
color 4F
set "WINX_BUILTIN=%SystemRoot%\System32\winx"
set "RESC_VOL="
echo Initializing Windows PE...
wpeinit
echo Looking for SwitchRescue\RESCUE.ID ...
for /l %%T in (1,1,10) do (
    call :scan
    if defined RESC_VOL goto found
    if %%T==1 call :rescan
    if %%T LSS 10 ping -n 4 127.0.0.1 >nul 2>&1
)
echo RESCUE.ID not found. Diagnosis will run without a log folder.
:found
set "RESC_SCRIPT=%WINX_BUILTIN%\Rescue-Menu.cmd"
if defined RESC_VOL if exist "%RESC_VOL%\SwitchRescue\Rescue-Menu.cmd" set "RESC_SCRIPT=%RESC_VOL%\SwitchRescue\Rescue-Menu.cmd"
if not exist "%RESC_SCRIPT%" (
    echo Rescue-Menu.cmd is missing. Dropping to a command prompt.
    goto prompt
)
call "%RESC_SCRIPT%" /auto
:prompt
echo.
echo Type  %RESC_SCRIPT%  to open the Rescue menu again.
cmd /k
exit /b 0

:scan
for %%D in (D E F G H I J K L M N O P Q R S T U V W Y Z C) do (
    if not defined RESC_VOL if exist "%%D:\SwitchRescue\RESCUE.ID" set "RESC_VOL=%%D:"
)
exit /b 0

:rescan
> "%TEMP%\rescue-rescan.txt" echo rescan
diskpart /s "%TEMP%\rescue-rescan.txt" >nul 2>&1
exit /b 0
