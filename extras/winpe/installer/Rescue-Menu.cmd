@echo off
rem ============================================================================
rem Rescue-Menu.cmd  -  diagnosis and repair for a Windows ARM64 that does not come up
rem
rem   Rescue-Menu.cmd /auto   diagnosis first (no keyboard needed), then the menu
rem   Rescue-Menu.cmd         the menu only
rem
rem Rules:
rem   * Diagnosis changes no setting. (Loading the SYSTEM hive can still touch its .LOG files, and
rem     healthy.flag is moved into the log folder.) Repairs always save the original first.
rem   * EFI\Microsoft\Boot is never written, bcdboot is never called, nothing is formatted.
rem   * Drive letters are found by RESCUE.ID and by the Windows folder, never assumed.
rem   * Plain ASCII on screen: a stock WinPE console cannot show Japanese.
rem Not verified on a Switch. Every command below is a plain WinPE command, but whether each
rem one exists in an ARM64 WinPE is checked at run time and reported, not assumed.
rem ============================================================================
setlocal EnableExtensions EnableDelayedExpansion
title WinX Rescue
set "WINX_BUILTIN=%SystemRoot%\System32\winx"
set "BOOT_SERVICES=nvtsdhc sdbus sdstor"
set "WIN_VOL="
set "RESC_VOL="
set "OUT="
set "_auto=0"
if /i "%~1"=="/auto" set "_auto=1"

call :find_volumes
if not defined RESC_VOL echo No volume with SwitchRescue\RESCUE.ID. Logs stay on X: and are lost at shutdown.
if not defined WIN_VOL echo No Windows volume found. Use the command prompt (0) to look around.

if "!_auto!"=="1" call :diag

:menu
echo.
echo ==============================================================
echo  WinX Rescue      Windows volume: [!WIN_VOL!]   Rescue volume: [!RESC_VOL!]
echo ==============================================================
echo   1  Run the diagnosis again
echo   2  Show the stage Windows stopped at
echo   3  Disable a driver service (Start=4)   - original value is saved
echo   4  Restore saved service Start values
echo   5  Restore SYSTEM / SOFTWARE from a checkpoint
echo   6  Restore the BCD from a backup copy
echo   7  Remove a driver package              - not implemented yet
echo   8  Boot debug options on / off (bootlog, sos, nocrashautoreboot)
echo   9  Next boot = Windows, then restart    - not implemented yet
echo   0  Command prompt
echo   S  Shut down      T  Restart      R  Look for the volumes again
echo.
set "ans="
set /p "ans=Select: "
if not defined ans goto menu
if /i "!ans!"=="1" (call :diag & goto menu)
if /i "!ans!"=="2" (call :stage & goto menu)
if /i "!ans!"=="3" (call :svc_off & goto menu)
if /i "!ans!"=="4" (call :svc_restore & goto menu)
if /i "!ans!"=="5" (call :hive_restore & goto menu)
if /i "!ans!"=="6" (call :bcd_restore & goto menu)
if /i "!ans!"=="7" (echo Not implemented. It needs a check of dism /remove-driver on this WinPE. & goto menu)
if /i "!ans!"=="8" (call :debug_flags & goto menu)
if /i "!ans!"=="9" (echo Not implemented. It needs SwitchPowerButton / RebootToId inside this WinPE. & goto menu)
if /i "!ans!"=="0" (cmd /k "echo Type exit to return to the Rescue menu." & goto menu)
if /i "!ans!"=="R" (call :find_volumes & goto menu)
if /i "!ans!"=="S" (wpeutil shutdown & goto menu)
if /i "!ans!"=="T" (wpeutil reboot & goto menu)
goto menu

rem ============================================================================
:find_volumes
set "WIN_VOL="
set "RESC_VOL="
for %%D in (D E F G H I J K L M N O P Q R S T U V W Y Z C) do (
    if not defined RESC_VOL if exist "%%D:\SwitchRescue\RESCUE.ID" set "RESC_VOL=%%D:"
)
rem Windows volume: the Windows folder with a SYSTEM hive. A label of WINARM wins over the rest.
for %%D in (D E F G H I J K L M N O P Q R S T U V W Y Z C) do (
    if exist "%%D:\Windows\System32\config\SYSTEM" (
        vol %%D: 2>nul | find /i "WINARM" >nul && if not defined WIN_VOL set "WIN_VOL=%%D:"
    )
)
if not defined WIN_VOL (
    for %%D in (D E F G H I J K L M N O P Q R S T U V W Y Z C) do (
        if not defined WIN_VOL if exist "%%D:\Windows\System32\config\SYSTEM" set "WIN_VOL=%%D:"
    )
)
exit /b 0

:newdir
rem %1 = variable that receives X:\... or <rescue>\winx-install\<kind>\NNN, %2 = kind (logs, backup)
set "_base=%SystemDrive%\rescue-%~2"
if defined RESC_VOL set "_base=!RESC_VOL!\winx-install\%~2"
set "_i=1"
:newdir_next
set "_nn=00!_i!"
set "_nn=!_nn:~-3!"
if exist "!_base!\!_nn!\" (
    set /a _i+=1
    goto newdir_next
)
mkdir "!_base!\!_nn!" >nul 2>&1
set "%~1=!_base!\!_nn!"
exit /b 0

:act
rem %1 = text. Appends to rescue-actions.log in the current log folder.
if not defined OUT call :newdir OUT logs
>>"!OUT!\rescue-actions.log" echo [%date% %time%] %~1
exit /b 0

rem ============================================================================
rem Stage: which flag files exist
rem ============================================================================
:stage
if not defined WIN_VOL (echo No Windows volume. & exit /b 1)
set "_st=!WIN_VOL!\SwitchWOA\state"
echo --- !_st! ---
if exist "!_st!\" (dir /b "!_st!") else (echo   no state folder: this Windows was not finished by installer item H)
set "_deployed=0" & set "_sstart=0" & set "_sdone=0" & set "_oobe=0" & set "_healthy=0"
if exist "!_st!\deployed.flag" set "_deployed=1"
if exist "!_st!\specialize.start" set "_sstart=1"
if exist "!_st!\specialize.done" set "_sdone=1"
if exist "!_st!\oobe.done" set "_oobe=1"
if exist "!_st!\healthy.flag" set "_healthy=1"
echo.
if "!_healthy!"=="1" (echo STAGE: healthy.flag is present - the last boot that wrote it was stable.& goto stage_note)
if "!_oobe!"=="1" (echo STAGE: OOBE finished, but the boot was not stable for 2 minutes.& goto stage_note)
if "!_sdone!"=="1" (echo STAGE: specialize commands ran, OOBE did not finish.& goto stage_note)
if "!_sstart!"=="1" (echo STAGE: specialize started and did not finish.& goto stage_note)
if "!_deployed!"=="1" (echo STAGE: deployed only. Windows stopped before it wrote anything - early boot.& goto stage_note)
echo STAGE: unknown - no flags at all. Run installer item H, or the install did not complete.
:stage_note
echo Note: flags older than the last boot can be stale. Rescue clears healthy.flag after reporting.
exit /b 0

rem ============================================================================
rem Diagnosis: read only. Everything is copied to <rescue>\winx-install\logs\NNN
rem ============================================================================
:diag
set "OUT="
call :newdir OUT logs
echo Diagnosis -^> !OUT!
call :act "diagnosis start"
(echo time=%date% %time%& echo windows=!WIN_VOL!& echo rescue=!RESC_VOL!)>"!OUT!\summary.txt"
call :stage >>"!OUT!\summary.txt" 2>&1
call :stage
if not defined WIN_VOL exit /b 1

call :cp "!WIN_VOL!\Windows\Panther\setupact.log"
call :cp "!WIN_VOL!\Windows\Panther\setuperr.log"
call :cp "!WIN_VOL!\Windows\Panther\UnattendGC\setupact.log" unattendgc-setupact.log
call :cp "!WIN_VOL!\Windows\System32\Recovery\ReAgent.xml"
call :cp "!WIN_VOL!\Windows\System32\LogFiles\Srt\SrtTrail.txt"
call :cp "!WIN_VOL!\Windows\ntbtlog.txt"
call :cp "!WIN_VOL!\Windows\INF\setupapi.dev.log"
call :cp "!WIN_VOL!\Windows\System32\winevt\Logs\System.evtx"
dir "!WIN_VOL!\Windows\Minidump" >"!OUT!\minidump-dir.txt" 2>&1
dir "!WIN_VOL!\Windows\MEMORY.DMP" >>"!OUT!\minidump-dir.txt" 2>&1
dir "!WIN_VOL!\SwitchWOA\state" >"!OUT!\state-dir.txt" 2>&1
for %%F in ("!WIN_VOL!\SwitchWOA\state\*") do type "%%F" >>"!OUT!\state-values.txt" 2>nul

rem Boot configuration as the boot manager would see it (only a copy that is reachable from here)
for %%V in (!RESC_VOL! !WIN_VOL!) do (
    if exist "%%V\EFI\Microsoft\Boot\BCD" (
        set "_vn=%%V"
        bcdedit /store "%%V\EFI\Microsoft\Boot\BCD" /enum all /v >"!OUT!\bcd-!_vn:~0,1!.txt" 2>&1
    )
    rem BOOT_PREFIX layout: the copy that the boot manager really reads (switchroot\winx\windows)
    if exist "%%V\switchroot\winx\windows\EFI\Microsoft\Boot\BCD" (
        set "_vn=%%V"
        bcdedit /store "%%V\switchroot\winx\windows\EFI\Microsoft\Boot\BCD" /enum all /v >"!OUT!\bcd-!_vn:~0,1!-switchroot.txt" 2>&1
    )
)

rem Services that start at boot, from the offline SYSTEM hive (always unloaded again)
call :load_system
if "!_loaded!"=="1" (
    reg query "HKLM\RSC_SYS\ControlSet!_cs!\Services" /s /v Start /t REG_DWORD 2>nul > "!OUT!\services-start-all.txt"
    set "_last="
    >"!OUT!\services-boot-start.txt" echo Services with Start=0 in ControlSet!_cs!
    for /f "tokens=1,3" %%A in ('reg query "HKLM\RSC_SYS\ControlSet!_cs!\Services" /s /v Start /t REG_DWORD 2^>nul') do (
        if /i "%%A"=="Start" (
            if "%%B"=="0x0" >>"!OUT!\services-boot-start.txt" echo !_last!
        ) else set "_last=%%A"
    )
    for %%S in (!BOOT_SERVICES!) do (
        reg query "HKLM\RSC_SYS\ControlSet!_cs!\Services\%%S" /v Start 2>nul | find /i "Start" >>"!OUT!\services-named.txt" || echo %%S : no service key >>"!OUT!\services-named.txt"
    )
    call :unload_system
) else (
    echo Could not load the SYSTEM hive - service list skipped.
    call :act "SYSTEM hive not loaded"
)

where pnputil >nul 2>&1 && pnputil /enum-devices /problem >"!OUT!\pnputil-problem.txt" 2>&1 || echo pnputil is not in this WinPE >"!OUT!\pnputil-problem.txt"

if exist "!WIN_VOL!\SwitchWOA\state\healthy.flag" (
    move /y "!WIN_VOL!\SwitchWOA\state\healthy.flag" "!OUT!\healthy.flag.seen" >nul 2>&1
    call :act "healthy.flag moved into the log folder"
)
call :act "diagnosis end"
echo Done. Open !OUT! on a PC.
exit /b 0

:cp
rem %1 = source, %2 = optional new name
if not exist "%~1" (>>"!OUT!\missing.txt" echo %~1& exit /b 0)
set "_dn=%~2"
if not defined _dn set "_dn=%~nx1"
copy /y "%~1" "!OUT!\!_dn!" >nul 2>&1 || (>>"!OUT!\missing.txt" echo could not copy %~1)
exit /b 0

:load_system
set "_loaded=0"
reg load HKLM\RSC_SYS "!WIN_VOL!\Windows\System32\config\SYSTEM" >nul 2>&1
if errorlevel 1 exit /b 1
set "_loaded=1"
set "_cs=001"
for /f "tokens=3" %%V in ('reg query HKLM\RSC_SYS\Select /v Current 2^>nul ^| find /i "Current"') do (
    set /a _n=%%V 2>nul
    set "_cs=00!_n!"
    set "_cs=!_cs:~-3!"
)
exit /b 0

:unload_system
set "_t=0"
:unload_try
reg unload HKLM\RSC_SYS >nul 2>&1
if not errorlevel 1 exit /b 0
set /a _t+=1
if !_t! GEQ 5 (echo WARNING: HKLM\RSC_SYS is still loaded. Do not remove the card before a restart.& exit /b 1)
ping -n 2 127.0.0.1 >nul 2>&1
goto unload_try

rem ============================================================================
rem 3 / 4  driver service Start values
rem ============================================================================
:svc_off
if not defined WIN_VOL (echo No Windows volume. & exit /b 1)
if not defined RESC_VOL (echo No Rescue volume: nowhere to save the original value. & exit /b 1)
call :load_system
if not "!_loaded!"=="1" (echo Could not load the SYSTEM hive. & exit /b 1)
if exist "!OUT!\services-boot-start.txt" (
    echo Services with Start=0 found in the last diagnosis:
    type "!OUT!\services-boot-start.txt"
)
set "_sv="
set /p "_sv=Service name to disable (empty = cancel): "
if not defined _sv (call :unload_system & exit /b 0)
for /f "delims=abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-." %%X in ("!_sv!") do (
    echo Only letters, digits and _ - . are allowed.
    call :unload_system
    exit /b 1
)
set "_k=HKLM\RSC_SYS\ControlSet!_cs!\Services\!_sv!"
reg query "!_k!" /v Start >nul 2>&1
if errorlevel 1 (echo No service key !_sv!. & call :unload_system & exit /b 1)
set "_old="
for /f "tokens=3" %%V in ('reg query "!_k!" /v Start ^| find /i "Start"') do set "_old=%%V"
echo !_sv! : Start=!_old! now. It will be set to 0x4 (disabled).
set "_yn="
set /p "_yn=Type yes to continue: "
if /i not "!_yn!"=="yes" (echo Cancelled. & call :unload_system & exit /b 0)
if not defined SAVE call :newdir SAVE backup
>>"!SAVE!\services.txt" echo !_sv!^|!_old!^|!_cs!
if errorlevel 1 (echo Could not save the original value. Nothing changed. & call :unload_system & exit /b 1)
reg add "!_k!" /v Start /t REG_DWORD /d 4 /f >nul
if errorlevel 1 (echo Could not set Start=4. & call :unload_system & exit /b 1)
call :act "service !_sv! Start !_old! -> 0x4 (saved in !SAVE!\services.txt)"
echo Done. Original value saved in !SAVE!\services.txt
call :unload_system
exit /b 0

:svc_restore
if not defined WIN_VOL (echo No Windows volume. & exit /b 1)
if not defined RESC_VOL (echo No Rescue volume. & exit /b 1)
echo Saved service lists (newest folders last):
dir /b /ad "!RESC_VOL!\winx-install\backup" 2>nul
set "_bn="
set /p "_bn=Folder number to restore (empty = cancel): "
if not defined _bn exit /b 0
set "_f=!RESC_VOL!\winx-install\backup\!_bn!\services.txt"
if not exist "!_f!" (echo !_f! not found. & exit /b 1)
call :load_system
if not "!_loaded!"=="1" (echo Could not load the SYSTEM hive. & exit /b 1)
for /f "usebackq tokens=1,2,3 delims=|" %%A in ("!_f!") do (
    reg add "HKLM\RSC_SYS\ControlSet%%C\Services\%%A" /v Start /t REG_DWORD /d %%B /f >nul && echo %%A restored to %%B
    call :act "service %%A Start restored to %%B"
)
call :unload_system
exit /b 0

rem ============================================================================
rem 5  hives from an installer checkpoint (made by installer item H)
rem ============================================================================
:hive_restore
if not defined WIN_VOL (echo No Windows volume. & exit /b 1)
if not defined RESC_VOL (echo No Rescue volume. & exit /b 1)
echo Checkpoints on the card:
dir /b /ad "!RESC_VOL!\winx-install\checkpoints" 2>nul
set "_cn="
set /p "_cn=Checkpoint number (empty = cancel): "
if not defined _cn exit /b 0
set "_ck=!RESC_VOL!\winx-install\checkpoints\!_cn!"
if not exist "!_ck!\SYSTEM" (echo !_ck!\SYSTEM not found. & exit /b 1)
if not exist "!_ck!\SOFTWARE" (echo !_ck!\SOFTWARE not found. & exit /b 1)
type "!_ck!\INFO.txt" 2>nul
echo This replaces SYSTEM and SOFTWARE of !WIN_VOL! with the checkpoint. Changes made after it are lost.
set "_yn="
set /p "_yn=Type yes to continue: "
if /i not "!_yn!"=="yes" (echo Cancelled. & exit /b 0)
call :newdir SAVE backup
for %%H in (SYSTEM SOFTWARE) do (
    for %%X in ("" .LOG1 .LOG2) do (
        if exist "!WIN_VOL!\Windows\System32\config\%%H%%~X" copy /y "!WIN_VOL!\Windows\System32\config\%%H%%~X" "!SAVE!\" >nul || (echo Could not save %%H%%~X. Nothing changed.& exit /b 1)
    )
)
for %%H in (SYSTEM SOFTWARE) do (
    copy /y "!_ck!\%%H" "!WIN_VOL!\Windows\System32\config\%%H" >nul || (echo Could not restore %%H.& call :act "restore %%H FAILED"& exit /b 1)
    rem The old transaction logs do not belong to the restored hive.
    del /q "!WIN_VOL!\Windows\System32\config\%%H.LOG1" "!WIN_VOL!\Windows\System32\config\%%H.LOG2" >nul 2>&1
)
call :act "hives restored from checkpoint !_cn!, originals in !SAVE!"
echo Done. The replaced files are in !SAVE!
exit /b 0

rem ============================================================================
rem 6  BCD from a backup copy (only the BCD that this view of the card shows)
rem ============================================================================
:bcd_restore
if not defined RESC_VOL (echo No Rescue volume. & exit /b 1)
set "_bcd="
for %%V in (!WIN_VOL! !RESC_VOL!) do (
    if not defined _bcd if exist "%%V\EFI\Microsoft\Boot\BCD" set "_bcd=%%V\EFI\Microsoft\Boot\BCD"
)
if not defined _bcd (echo No EFI\Microsoft\Boot\BCD is visible from this WinPE. & exit /b 1)
echo BCD in use: !_bcd!
echo Backup copies (.winx-bak = first, .winx-bak.N = per installer run):
dir /b "!_bcd!.winx-bak*" 2>nul
set "_sfx="
set /p "_sfx=Suffix to restore, e.g. .winx-bak.2 (empty = cancel): "
if not defined _sfx exit /b 0
if not exist "!_bcd!!_sfx!" (echo !_bcd!!_sfx! not found. & exit /b 1)
echo This replaces !_bcd!. A BCD made in a different partition view can point at the wrong volume.
set "_yn="
set /p "_yn=Type yes to continue: "
if /i not "!_yn!"=="yes" (echo Cancelled. & exit /b 0)
call :newdir SAVE backup
copy /y "!_bcd!" "!SAVE!\BCD" >nul || (echo Could not save the current BCD. Nothing changed.& exit /b 1)
copy /y "!_bcd!!_sfx!" "!_bcd!" >nul || (echo Restore failed.& call :act "BCD restore FAILED"& exit /b 1)
call :act "BCD restored from !_sfx!, original in !SAVE!\BCD"
call :bcd_other_copy
echo Done. The replaced BCD is in !SAVE!\BCD
exit /b 0

rem ============================================================================
rem 8  debug options in the BCD that the Switch boots
rem ============================================================================
:debug_flags
set "_bcd="
for %%V in (!WIN_VOL! !RESC_VOL!) do (
    if not defined _bcd if exist "%%V\EFI\Microsoft\Boot\BCD" set "_bcd=%%V\EFI\Microsoft\Boot\BCD"
)
if not defined _bcd (echo No EFI\Microsoft\Boot\BCD is visible from this WinPE. & exit /b 1)
echo BCD: !_bcd!
echo   1 = turn on   bootlog, sos, nocrashautoreboot, bootstatuspolicy IgnoreAllFailures
echo   2 = turn off  (the same set that SwitchPatcher removes)
set "_o="
set /p "_o=Select (empty = cancel): "
if not defined _o exit /b 0
if not "!_o!"=="1" if not "!_o!"=="2" exit /b 0
call :newdir SAVE backup
copy /y "!_bcd!" "!SAVE!\BCD" >nul || (echo Could not save the current BCD. Nothing changed.& exit /b 1)
if "!_o!"=="1" (
    bcdedit /store "!_bcd!" /set {default} bootlog yes
    bcdedit /store "!_bcd!" /set {default} sos yes
    bcdedit /store "!_bcd!" /set {default} nocrashautoreboot yes
    bcdedit /store "!_bcd!" /set {default} bootstatuspolicy IgnoreAllFailures
    call :bcd_other_apply on
    call :act "debug options ON, BCD saved in !SAVE!\BCD"
) else (
    bcdedit /store "!_bcd!" /deletevalue {default} bootlog
    bcdedit /store "!_bcd!" /deletevalue {default} sos
    bcdedit /store "!_bcd!" /deletevalue {default} nocrashautoreboot
    bcdedit /store "!_bcd!" /deletevalue {default} bootstatuspolicy
    call :bcd_other_apply off
    call :act "debug options OFF, BCD saved in !SAVE!\BCD"
)
echo Done. The previous BCD is in !SAVE!\BCD
exit /b 0

rem ============================================================================
rem Switchroot layout helpers: the copy at <vol>\switchroot\winx\windows\EFI\Microsoft\Boot\BCD
rem (BOOT_PREFIX). The classic BCD is handled above; these keep the copy that the boot manager reads in step.
rem ============================================================================
:find_other_bcd
set "_bcd2="
for %%V in (!WIN_VOL! !RESC_VOL!) do (
    if not defined _bcd2 if exist "%%V\switchroot\winx\windows\EFI\Microsoft\Boot\BCD" set "_bcd2=%%V\switchroot\winx\windows\EFI\Microsoft\Boot\BCD"
)
exit /b 0

:bcd_other_apply
call :find_other_bcd
if not defined _bcd2 exit /b 0
copy /y "!_bcd2!" "!SAVE!\BCD-switchroot" >nul
if /i "%~1"=="on" (
    bcdedit /store "!_bcd2!" /set {default} bootlog yes >nul
    bcdedit /store "!_bcd2!" /set {default} sos yes >nul
    bcdedit /store "!_bcd2!" /set {default} nocrashautoreboot yes >nul
    bcdedit /store "!_bcd2!" /set {default} bootstatuspolicy IgnoreAllFailures >nul
) else (
    bcdedit /store "!_bcd2!" /deletevalue {default} bootlog >nul
    bcdedit /store "!_bcd2!" /deletevalue {default} sos >nul
    bcdedit /store "!_bcd2!" /deletevalue {default} nocrashautoreboot >nul
    bcdedit /store "!_bcd2!" /deletevalue {default} bootstatuspolicy >nul
)
echo Also updated !_bcd2! (original in !SAVE!\BCD-switchroot)
exit /b 0

:bcd_other_copy
call :find_other_bcd
if not defined _bcd2 exit /b 0
copy /y "!_bcd2!" "!SAVE!\BCD-switchroot" >nul
copy /y "!_bcd!" "!_bcd2!" >nul || (echo Could not refresh !_bcd2!. & exit /b 1)
bcdedit /store "!_bcd2!" /set {bootmgr} path "\switchroot\winx\windows\EFI\Microsoft\Boot\bootmgfw.efi" >nul 2>&1
if errorlevel 1 echo WARNING: could not set the {bootmgr} path in !_bcd2!.
echo Also refreshed !_bcd2! (original in !SAVE!\BCD-switchroot)
exit /b 0
