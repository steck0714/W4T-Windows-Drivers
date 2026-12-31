@echo off
rem ============================================================================
rem Winx-Install.cmd  -  manual Windows ARM64 installer for WinX (runs in ARM64 WinPE)
rem
rem Every step of the Stage 6 procedure (docs/hdh001-home/README.md) as a menu item:
rem   apply image -> trust test certificate -> add drivers -> boot storage services
rem   -> BCDBoot + test signing -> verify.
rem Each step can be run alone, in any order, and as many times as needed.
rem Settings come from winx-install.ini (see winx-install.sample.ini). Screen text
rem is plain ASCII on purpose: a stock WinPE console cannot show Japanese.
rem
rem Safety rules (kept from SwitchPatcher's design):
rem   * X: and the WinPE system drive are never touched.
rem   * The target must be empty before an image is applied.
rem   * Nothing is wiped or formatted without typing "yes" AND the drive letter.
rem   * Offline registry hives are always unloaded again.
rem ============================================================================
setlocal EnableExtensions EnableDelayedExpansion
title WinX WinPE manual installer
color 1F

set "SELF=%~dp0"
if "%SELF:~-1%"=="\" set "SELF=%SELF:~0,-1%"
set "LOGDIR=%SystemDrive%\winx-logs"
if not exist "%LOGDIR%\" mkdir "%LOGDIR%"
set "LOG=%LOGDIR%\winx-install.log"

rem ---- defaults (every one can be overridden in winx-install.ini) ----
set "TARGET="
set "TARGET_LABEL=WINARM"
set "BOOT_VOL="
set "IMAGE="
set "INDEX="
set "KIT="
set "CERT="
set "THUMBPRINT="
set "SKIP_CERT=0"
set "TESTSIGNING=1"
set "BOOT_SERVICES=nvtsdhc sdbus sdstor"
set "FORCE_SERVICE_KEYS=0"
set "DRIVER_MODE=auto"
set "FORCE_UNSIGNED=0"
set "WINRE=1"
set "WINRE_INFS=nvtsdhc tegra210gpio tegra210i2c switchpwrbtn switchtouch switchjoy switchfan switchbattery tegraxusb"
set "ALLOW_FORMAT=0"
set "AUTO=0"
set "CONFIRM=1"
set "SD_LOADER="
rem Boot-file root on BOOT_VOL (relative, e.g. switchroot\winx\windows). Empty = classic layout
rem (\EFI\Microsoft\Boot, \EFI\Boot\bootaa64.efi). Set = <prefix>\EFI\Microsoft\Boot\{bootmgfw.efi,BCD}
rem and the SD loader as <prefix>\EFI\BOOT\BOOTAA64.EFI.
set "BOOT_PREFIX="
set "REQUIRE_RESCUE=0"
set "RESCUE_VOL="

if not defined WINX_DATA call :find_data
set "INI=%SELF%\winx-install.ini"
if defined WINX_DATA if exist "%WINX_DATA%\winx-install.ini" set "INI=%WINX_DATA%\winx-install.ini"
if exist "%INI%" (
    for /f "usebackq eol=# tokens=1,* delims==" %%A in ("%INI%") do (
        for %%K in (TARGET TARGET_LABEL BOOT_VOL IMAGE INDEX KIT CERT THUMBPRINT SKIP_CERT TESTSIGNING BOOT_SERVICES FORCE_SERVICE_KEYS DRIVER_MODE FORCE_UNSIGNED WINRE WINRE_INFS ALLOW_FORMAT AUTO CONFIRM SD_LOADER BOOT_PREFIX REQUIRE_RESCUE) do (
            if /i "%%A"=="%%K" set "%%K=%%B"
        )
    )
)
if defined TARGET call :norm_drive TARGET
if defined BOOT_VOL call :norm_drive BOOT_VOL
call :log "==== session start. ini=%INI% data=%WINX_DATA% ===="

if "!AUTO!"=="1" (
    call :run_all
    call :s_savelog
    echo.
    pause
)

:menu
cls
echo ==============================================================
echo  WinX WinPE manual installer  -  Windows ARM64 for Switch
echo ==============================================================
echo  Target Windows volume : [!TARGET!]   expected label [!TARGET_LABEL!]
echo  Boot files volume     : [!BOOT_VOL!]   blank = same as target
echo  Image / index         : [!IMAGE!] / [!INDEX!]
echo  Driver kit            : [!KIT!]
echo.
echo   1  List disks, volumes and problem devices
echo   2  Assign a drive letter to a volume
echo   3  Choose the target volume
echo   4  Empty the target volume  - keeps the NTFS volume and its serial
echo   5  Choose the image and apply it with DISM
echo   6  Trust the test certificate in the offline Windows
echo   7  Add drivers with DISM
echo   8  Set boot storage services to Start=0
echo   W  Add drivers and certificate to the recovery image (WinRE)
echo   9  Create boot files with BCDBoot and set test signing
echo   A  Verify the result
echo   H  Finish: checkpoint, first-boot state flags, deployed.flag  (after A passes)
echo   R  Run 5 to 9, W, A and H in order
echo   F  Format the target  - only when ALLOW_FORMAT=1
echo   S  Save the log to the WINX_INSTALL_HERE volume
echo   C  Command prompt     T  Restart     Q  Leave this menu
echo.
set "ans="
set /p "ans=Select: "
if not defined ans goto menu
if /i "!ans!"=="1" (call :s_list & goto menu_pause)
if /i "!ans!"=="2" (call :s_assign & goto menu_pause)
if /i "!ans!"=="3" (call :s_target & goto menu_pause)
if /i "!ans!"=="4" (call :s_wipe & goto menu_pause)
if /i "!ans!"=="5" (call :s_image & goto menu_pause)
if /i "!ans!"=="6" (call :s_cert & goto menu_pause)
if /i "!ans!"=="7" (call :s_drivers & goto menu_pause)
if /i "!ans!"=="8" (call :s_services & goto menu_pause)
if /i "!ans!"=="9" (call :s_boot & goto menu_pause)
if /i "!ans!"=="W" (call :s_winre & goto menu_pause)
if /i "!ans!"=="A" (call :s_verify & goto menu_pause)
if /i "!ans!"=="H" (call :s_final & goto menu_pause)
if /i "!ans!"=="R" (call :run_all & goto menu_pause)
if /i "!ans!"=="F" (call :s_format & goto menu_pause)
if /i "!ans!"=="S" (call :s_savelog & goto menu_pause)
if /i "!ans!"=="C" (cmd /k "echo Type exit to return to the menu." & goto menu)
if /i "!ans!"=="T" (wpeutil reboot & goto menu)
if /i "!ans!"=="Q" goto leave
goto menu

:menu_pause
echo.
pause
goto menu

:leave
call :log "==== session end ===="
call :s_savelog
exit /b 0

rem ============================================================================
rem helpers
rem ============================================================================
:log
>>"%LOG%" echo [%date% %time%] %~1
exit /b 0

:norm_drive
rem %1 = name of a variable that holds a drive letter; keeps only "X:"
set "_v=!%~1!"
if not defined _v exit /b 0
set "_v=!_v:~0,1!:"
set "%~1=!_v!"
exit /b 0

:ask
rem %1 = variable name, %2 = prompt. Empty input keeps the current value.
set "_in="
set /p "_in=%~2 [!%~1!]: "
if defined _in set "%~1=!_in!"
exit /b 0

:confirm
if "!CONFIRM!"=="0" exit /b 0
set "_yn="
set /p "_yn=%~1 - type yes to continue: "
if /i "!_yn!"=="yes" exit /b 0
echo Cancelled.
exit /b 1

:confirm_letter
rem %1 = drive such as W: ; the person must type the letter again
if "!CONFIRM!"=="0" exit /b 0
set "_tl="
set /p "_tl=Type the drive letter of %~1 again: "
if /i "!_tl:~0,1!:"=="%~1" exit /b 0
echo Letter mismatch. Cancelled.
exit /b 1

:accept_rc
rem Accept 0 and 3010 (installed, restart required). Call right after the command.
set "_rc=!errorlevel!"
if "!_rc!"=="0" exit /b 0
if "!_rc!"=="3010" exit /b 0
echo Failed with exit code !_rc!.
call :log "failed rc=!_rc!"
exit /b 1

:find_data
rem A volume that holds WINX_INSTALL_HERE.txt carries the data folder winx-install
set "WINX_VOL="
for %%D in (D E F G H I J K L M N O P Q R S T U V W Y Z C) do (
    if not defined WINX_VOL if exist "%%D:\WINX_INSTALL_HERE.txt" set "WINX_VOL=%%D:"
)
if defined WINX_VOL if exist "%WINX_VOL%\winx-install\" set "WINX_DATA=%WINX_VOL%\winx-install"
exit /b 0

:chk_target
if not defined TARGET (
    echo No target volume yet. Use item 3 first.
    exit /b 1
)
set "TARGET=!TARGET:~0,1!:"
if /i "!TARGET!"=="X:" (
    echo Refusing X: - that is the WinPE RAM disk.
    exit /b 1
)
if /i "!TARGET!"=="%SystemDrive%" (
    echo Refusing the WinPE system drive.
    exit /b 1
)
if not exist "!TARGET!\" (
    echo !TARGET! does not exist.
    exit /b 1
)
if defined TARGET_LABEL (
    set "_lblok=0"
    vol !TARGET! 2>nul | find /i "!TARGET_LABEL!" >nul && set "_lblok=1"
    if "!_lblok!"=="0" (
        echo WARNING: the label of !TARGET! is not !TARGET_LABEL!.
        vol !TARGET!
        call :confirm "Use !TARGET! anyway" || exit /b 1
    )
)
exit /b 0

:is_empty
rem returns 0 when the target holds nothing but System Volume Information / $RECYCLE.BIN
set "_n=0"
for /f "delims=" %%I in ('dir /b /a "!TARGET!\" 2^>nul') do (
    if /i not "%%I"=="System Volume Information" if /i not "%%I"=="$RECYCLE.BIN" set /a "_n+=1" >nul
)
if !_n! GTR 0 exit /b 1
exit /b 0

rem ============================================================================
rem 1  list
rem ============================================================================
:s_list
echo --- diskpart: list disk / list volume ---
(echo rescan& echo list disk& echo list volume)>"%LOGDIR%\dp-list.txt"
diskpart /s "%LOGDIR%\dp-list.txt"
echo.
echo --- devices with a problem ---
pnputil /enum-devices /problem
echo.
echo --- connected keyboards / mice ---
pnputil /enum-devices /connected /class Keyboard
pnputil /enum-devices /connected /class HIDClass
exit /b 0

rem ============================================================================
rem 2  assign a drive letter (the SD volumes often have none)
rem ============================================================================
:s_assign
echo Run item 1 first and note the volume number.
set "_vn="
set "_vl="
set /p "_vn=Volume number: "
set /p "_vl=New drive letter: "
if not defined _vn exit /b 1
if not defined _vl exit /b 1
for /f "delims=0123456789" %%X in ("!_vn!") do (
    echo The volume number must be digits only.
    exit /b 1
)
set "_vl=!_vl:~0,1!"
if exist "!_vl!:\" (
    echo !_vl!: is already in use.
    exit /b 1
)
(echo select volume !_vn!& echo assign letter=!_vl!)>"%LOGDIR%\dp-assign.txt"
diskpart /s "%LOGDIR%\dp-assign.txt"
call :log "assign volume !_vn! letter !_vl!"
exit /b 0

rem ============================================================================
rem 3  choose the target
rem ============================================================================
:s_target
(echo list volume)>"%LOGDIR%\dp-vol.txt"
diskpart /s "%LOGDIR%\dp-vol.txt"
call :ask TARGET "Target Windows volume letter"
if defined TARGET call :norm_drive TARGET
set "_bv="
set /p "_bv=Boot files volume letter, - for same as target [!BOOT_VOL!]: "
if "!_bv!"=="-" set "BOOT_VOL="
if defined _bv if not "!_bv!"=="-" set "BOOT_VOL=!_bv!"
if defined BOOT_VOL call :norm_drive BOOT_VOL
call :chk_target
exit /b %errorlevel%

rem ============================================================================
rem 4  empty the target, keep the filesystem (WINARM's NTFS serial is baked into BL33)
rem ============================================================================
:s_wipe
call :chk_target || exit /b 1
echo This deletes EVERYTHING on !TARGET! but keeps the NTFS volume and its serial number.
call :confirm "Empty !TARGET!" || exit /b 1
call :confirm_letter !TARGET! || exit /b 1
call :log "wipe !TARGET!"
for /f "delims=" %%I in ('dir /b /a:d "!TARGET!\" 2^>nul') do (
    if /i not "%%I"=="System Volume Information" if /i not "%%I"=="$RECYCLE.BIN" (
        attrib -s -h -r "!TARGET!\%%I" >nul 2>&1
        rd /s /q "!TARGET!\%%I"
    )
)
for /f "delims=" %%I in ('dir /b /a:-d "!TARGET!\" 2^>nul') do (
    attrib -s -h -r "!TARGET!\%%I" >nul 2>&1
    del /f /q "!TARGET!\%%I"
)
call :is_empty
if errorlevel 1 (
    echo Some items could not be deleted. Check item C and delete them by hand.
    exit /b 1
)
echo !TARGET! is empty.
exit /b 0

rem ============================================================================
rem F  format (off by default)
rem ============================================================================
:s_format
if not "!ALLOW_FORMAT!"=="1" (
    echo Formatting is disabled. Use item 4 to empty the volume instead.
    echo Set ALLOW_FORMAT=1 in winx-install.ini only if you really want a new filesystem.
    exit /b 1
)
call :chk_target || exit /b 1
echo A new NTFS volume gets a NEW SERIAL NUMBER and may change the layout.
echo A card-specific BL33 / nvtsdhc pair built from winarm-target.h will no longer match it.
echo It would have to be generated and built again with configure-target.py.
call :confirm "Format !TARGET! as NTFS 4096-byte clusters" || exit /b 1
call :confirm_letter !TARGET! || exit /b 1
call :log "format !TARGET!"
set "_L=!TARGET:~0,1!"
(echo select volume !_L!& echo format fs=ntfs quick label=!TARGET_LABEL! unit=4096)>"%LOGDIR%\dp-format.txt"
diskpart /s "%LOGDIR%\dp-format.txt"
exit /b %errorlevel%

rem ============================================================================
rem 5  image
rem ============================================================================
:find_image
if defined IMAGE if exist "!IMAGE!" exit /b 0
set "IMAGE="
if defined WINX_DATA (
    if exist "%WINX_DATA%\install.wim" set "IMAGE=%WINX_DATA%\install.wim"
    if not defined IMAGE if exist "%WINX_DATA%\install.esd" set "IMAGE=%WINX_DATA%\install.esd"
)
for %%D in (D E F G H I J K L M N O P Q R S T U V W Y Z C) do (
    if not defined IMAGE if exist "%%D:\sources\install.wim" set "IMAGE=%%D:\sources\install.wim"
    if not defined IMAGE if exist "%%D:\sources\install.esd" set "IMAGE=%%D:\sources\install.esd"
    if not defined IMAGE if exist "%%D:\winx-install\install.wim" set "IMAGE=%%D:\winx-install\install.wim"
    if not defined IMAGE if exist "%%D:\winx-install\install.esd" set "IMAGE=%%D:\winx-install\install.esd"
)
exit /b 0

:s_image
call :chk_target || exit /b 1
call :find_image
if "!AUTO!"=="1" (
    if not defined IMAGE (
        echo IMAGE is not set and no install.wim or install.esd was found.
        exit /b 1
    )
) else (
    call :ask IMAGE "Path of install.wim or install.esd"
)
if not defined IMAGE exit /b 1
if not exist "!IMAGE!" (
    echo Not found: !IMAGE!
    exit /b 1
)
echo A WIM larger than 4 GiB cannot sit on FAT32. Keep it on NTFS or exFAT.
echo.
dism /English /Get-WimInfo /WimFile:"!IMAGE!"
if errorlevel 1 (
    echo DISM could not read the image. Split .swm files are not supported here.
    exit /b 1
)
if "!AUTO!"=="1" (
    if not defined INDEX (
        echo INDEX is not set in the ini.
        exit /b 1
    )
) else (
    call :ask INDEX "Edition index to apply"
)
if not defined INDEX exit /b 1
dism /English /Get-WimInfo /WimFile:"!IMAGE!" /Index:!INDEX! >"%LOGDIR%\wiminfo.txt" 2>&1
if errorlevel 1 (
    echo Index !INDEX! was not found in the image.
    exit /b 1
)
set "_arch="
set "_ver="
for /f "tokens=2 delims=:" %%V in ('findstr /b /c:"Architecture" "%LOGDIR%\wiminfo.txt"') do set "_arch=%%V"
rem "Version :" with a space is the image line; the DISM banner prints "Version:" without one
for /f "tokens=2 delims=:" %%V in ('findstr /b /c:"Version :" "%LOGDIR%\wiminfo.txt"') do set "_ver=%%V"
echo Architecture:!_arch!   Version:!_ver!
echo !_arch!| find /i "arm64" >nul
if errorlevel 1 (
    echo This edition is not ARM64. Pick an ARM64 index.
    exit /b 1
)
set "_build="
if defined _ver for /f "tokens=3 delims=. " %%B in ("!_ver!") do set "_build=%%B"
if defined _build if !_build! GEQ 26100 (
    echo NOTE: build !_build! is Windows 11 24H2 or newer. It needs ARMv8.1 atomics.
    echo       The Cortex-A57 of the Switch only runs it with LSE emulation such as lift81.
    echo       The tested builds are 22000, 22621 and 22631.
    call :confirm "Apply build !_build! anyway" || exit /b 1
)
if exist "!TARGET!\Windows\" (
    echo !TARGET! already holds a Windows directory. Applying over it is not an update.
    echo Empty the volume with item 4 first.
    exit /b 1
)
call :is_empty
if errorlevel 1 (
    echo !TARGET! is not empty. Empty it with item 4 first.
    exit /b 1
)
echo.
echo Apply index !INDEX! of !IMAGE! to !TARGET!\
call :confirm "Apply the image" || exit /b 1
call :log "apply !IMAGE! index !INDEX! to !TARGET!"
dism /Apply-Image /ImageFile:"!IMAGE!" /Index:!INDEX! /ApplyDir:!TARGET!\
if errorlevel 1 (
    call :log "apply failed rc=!errorlevel!"
    echo Apply failed. See %LOGDIR%\dism.log and X:\Windows\Logs\DISM\dism.log.
    exit /b 1
)
call :log "apply ok"
echo Image applied.
exit /b 0

rem ============================================================================
rem 6  certificate
rem ============================================================================
:find_cert
if defined CERT if exist "!CERT!" exit /b 0
set "CERT="
for %%P in ("!KIT!" "!WINX_DATA!" "!SELF!") do (
    if not "%%~P"=="" if not defined CERT if exist "%%~P\*.cer" (
        for /f "delims=" %%F in ('dir /b /o:n "%%~P\*.cer" 2^>nul') do if not defined CERT set "CERT=%%~P\%%F"
    )
)
if defined CERT exit /b 0
if "!AUTO!"=="1" exit /b 1
set /p "CERT=Path of the public .cer that signed the drivers (empty = none): "
if not defined CERT exit /b 1
if not exist "!CERT!" (
    echo Not found: !CERT!
    set "CERT="
    exit /b 1
)
exit /b 0

:get_thumb
set "THUMBPRINT="
set "_h="
for /f "tokens=2 delims=:" %%H in ('certutil -dump "%~1" ^| findstr /c:"Cert Hash(sha1)"') do set "_h=%%H"
if defined _h set "THUMBPRINT=!_h: =!"
exit /b 0

:s_cert
if "!SKIP_CERT!"=="1" (
    echo SKIP_CERT=1 - certificate step skipped.
    exit /b 0
)
call :chk_target || exit /b 1
if not exist "!TARGET!\Windows\System32\config\SOFTWARE" (
    echo No Windows on !TARGET!. Apply the image first.
    exit /b 1
)
call :cert_prepare || exit /b 1
call :cert_into "!TARGET!\Windows\System32\config\SOFTWARE" || exit /b 1
echo Certificate trusted in the offline Windows.
exit /b 0

:cert_prepare
rem Find the .cer and its thumbprint, and add it to the WinPE stores (source of the offline copy).
call :find_kit
call :find_cert
if errorlevel 1 (
    echo No certificate. Set CERT in the ini, or SKIP_CERT=1 when no test-signed driver is used.
    exit /b 1
)
if not exist "%SystemRoot%\System32\certutil.exe" (
    echo certutil.exe is not in this WinPE. Use the ARM64 SDK certmgr.exe instead:
    echo   certmgr.exe -add -c cert.cer -s -r localMachine Root
    echo   certmgr.exe -add -c cert.cer -s -r localMachine TrustedPublisher
    echo then copy the two certificate keys into the offline SOFTWARE hive as in the Stage 6 guide.
    exit /b 1
)
if not defined THUMBPRINT call :get_thumb "!CERT!"
if not defined THUMBPRINT (
    echo Could not read the thumbprint. Set THUMBPRINT in the ini.
    exit /b 1
)
echo Certificate: !CERT!
echo Thumbprint : !THUMBPRINT!
call :log "cert !CERT! thumb !THUMBPRINT!"
certutil -addstore -f Root "!CERT!" >nul
if errorlevel 1 exit /b 1
certutil -addstore -f TrustedPublisher "!CERT!" >nul
if errorlevel 1 exit /b 1
exit /b 0

:cert_into
rem %1 = offline SOFTWARE hive file
reg load HKLM\WINX_SW "%~1" >nul
if errorlevel 1 (
    echo Could not load the offline SOFTWARE hive.
    exit /b 1
)
set "_certfail=0"
for %%S in (Root TrustedPublisher) do (
    reg copy "HKLM\SOFTWARE\Microsoft\SystemCertificates\%%S\Certificates\!THUMBPRINT!" "HKLM\WINX_SW\Microsoft\SystemCertificates\%%S\Certificates\!THUMBPRINT!" /s /f >nul
    if errorlevel 1 set "_certfail=1"
)
call :unload_hive HKLM\WINX_SW
if "!_certfail!"=="1" (
    echo Copying the certificate into the offline hive failed.
    exit /b 1
)
exit /b 0

:unload_hive
reg unload %1 >nul 2>&1
if not errorlevel 1 exit /b 0
ping -n 3 127.0.0.1 >nul
reg unload %1 >nul 2>&1
if errorlevel 1 (
    echo WARNING: could not unload %1. Restart WinPE before booting this card.
    call :log "hive %1 still loaded"
    exit /b 1
)
exit /b 0

rem ============================================================================
rem 7  drivers
rem ============================================================================
:find_kit
if defined KIT if exist "!KIT!\" exit /b 0
set "KIT="
if defined WINX_DATA (
    if exist "%WINX_DATA%\Stage6Kit\" set "KIT=%WINX_DATA%\Stage6Kit"
    if not defined KIT if exist "%WINX_DATA%\drivers\" set "KIT=%WINX_DATA%\drivers"
)
for %%D in (D E F G H I J K L M N O P Q R S T U V W Y Z C) do (
    if not defined KIT if exist "%%D:\Stage6Kit\" set "KIT=%%D:\Stage6Kit"
)
if defined KIT exit /b 0
exit /b 1

:s_drivers
call :chk_target || exit /b 1
if not exist "!TARGET!\Windows\System32\config\SYSTEM" (
    echo No Windows on !TARGET!. Apply the image first.
    exit /b 1
)
call :find_kit
if errorlevel 1 (
    if "!AUTO!"=="1" (
        echo KIT is not set and no Stage6Kit folder was found.
        exit /b 1
    )
    set /p "KIT=Folder with the signed driver packages: "
)
if not defined KIT exit /b 1
if not exist "!KIT!\" (
    echo Not found: !KIT!
    exit /b 1
)
set "_mode=!DRIVER_MODE!"
if /i "!_mode!"=="auto" (
    if exist "!KIT!\Install-LiteSystem.cmd" (set "_mode=stage6") else set "_mode=recurse"
)
echo Driver kit: !KIT!   mode: !_mode!
call :log "drivers kit=!KIT! mode=!_mode!"
if /i "!_mode!"=="stage6" goto drv_stage6

set "_fu="
if "!FORCE_UNSIGNED!"=="1" set "_fu=/ForceUnsigned"
dism /Image:!TARGET!\ /Add-Driver /Driver:"!KIT!" /Recurse !_fu!
call :accept_rc || exit /b 1
goto drv_done

:drv_stage6
rem Same order as the Stage 6 guide, section 3
if exist "!KIT!\nvtsdhc\nvtsdhc.inf" (
    dism /Image:!TARGET!\ /Add-Driver /Driver:"!KIT!\nvtsdhc\nvtsdhc.inf"
    call :accept_rc || exit /b 1
)
if exist "!KIT!\Install-LiteTouch.cmd" (
    call "!KIT!\Install-LiteTouch.cmd" offline !TARGET!\
    call :accept_rc || exit /b 1
)
if exist "!KIT!\Install-LiteSystem.cmd" (
    call "!KIT!\Install-LiteSystem.cmd" offline !TARGET!\
    call :accept_rc || exit /b 1
)
if exist "!KIT!\LiteTouchCheck.exe" (
    if not exist "!TARGET!\Users\Public\Desktop\" mkdir "!TARGET!\Users\Public\Desktop"
    copy /y "!KIT!\LiteTouchCheck.exe" "!TARGET!\Users\Public\Desktop\LiteTouchCheck.exe" >nul
)

:drv_done
dism /Image:!TARGET!\ /Get-Drivers /Format:Table >"%LOGDIR%\drivers-after.txt" 2>&1
type "%LOGDIR%\drivers-after.txt"
echo Driver list saved to %LOGDIR%\drivers-after.txt
exit /b 0

rem ============================================================================
rem W  recovery image (WinRE): storage / input drivers and the certificate
rem ============================================================================
:s_winre
if not "!WINRE!"=="1" (
    echo WINRE is not 1 - recovery image step skipped.
    exit /b 0
)
call :chk_target || exit /b 1
set "_wim=!TARGET!\Windows\System32\Recovery\Winre.wim"
if not exist "!TARGET!\Windows\System32\Recovery\" (
    echo No Windows on !TARGET!. Apply the image first.
    exit /b 1
)
attrib -s -h -r "!_wim!" >nul 2>&1
if not exist "!_wim!" (
    echo NOTE: this image has no Winre.wim, so there is no recovery menu to prepare.
    call :log "winre: no Winre.wim"
    exit /b 0
)
call :find_kit
if errorlevel 1 (
    echo No driver kit. Set KIT in the ini.
    exit /b 1
)
if not "!SKIP_CERT!"=="1" (call :cert_prepare || exit /b 1)
if not exist "!_wim!.winx-bak" (
    copy /y "!_wim!" "!_wim!.winx-bak" >nul
    if errorlevel 1 (
        echo Could not back up Winre.wim. Nothing was changed.
        exit /b 1
    )
)
set "_mnt=!TARGET!\winx-winre-mount"
set "_scr=!TARGET!\winx-winre-scratch"
if not exist "!_mnt!\" mkdir "!_mnt!"
if not exist "!_scr!\" mkdir "!_scr!"
call :log "winre: mount !_wim!"
dism /Mount-Image /ImageFile:"!_wim!" /Index:1 /MountDir:"!_mnt!" /ScratchDir:"!_scr!"
if errorlevel 1 (
    echo Could not mount Winre.wim.
    call :log "winre: mount failed"
    goto winre_clean_fail
)
set "_fu="
if "!FORCE_UNSIGNED!"=="1" set "_fu=/ForceUnsigned"
set "_sd=0"
set "_wrfail=0"
for %%N in (!WINRE_INFS!) do (
    for /f "delims=" %%F in ('dir /b /s /a-d "!KIT!\%%N.inf" 2^>nul') do (
        dism /Image:"!_mnt!" /Add-Driver /Driver:"%%F" /ScratchDir:"!_scr!" !_fu!
        if errorlevel 1 (
            set "_wrfail=1"
        ) else (
            if /i "%%N"=="nvtsdhc" set "_sd=1"
        )
    )
)
if "!_wrfail!"=="1" goto winre_discard
if not "!SKIP_CERT!"=="1" (call :cert_into "!_mnt!\Windows\System32\config\SOFTWARE" || goto winre_discard)
dism /Unmount-Image /MountDir:"!_mnt!" /Commit /ScratchDir:"!_scr!"
if errorlevel 1 goto winre_discard
rd /s /q "!_scr!" >nul 2>&1
rd "!_mnt!" >nul 2>&1
call :log "winre: done sd=!_sd!"
if "!_sd!"=="0" echo WARNING: nvtsdhc.inf was not in the kit. The recovery menu may not see Windows on the SD card.
echo Recovery image prepared. Backup: !_wim!.winx-bak
exit /b 0

:winre_discard
echo Failed. Discarding the changes to Winre.wim.
call :log "winre: discard"
dism /Unmount-Image /MountDir:"!_mnt!" /Discard
:winre_clean_fail
rd /s /q "!_scr!" >nul 2>&1
rd "!_mnt!" >nul 2>&1
exit /b 1

rem ============================================================================
rem 8  boot storage services
rem ============================================================================
:set_service
rem %1 = service name. Uses _hive and _cs from :s_services
reg query "!_hive!\ControlSet!_cs!\Services\%1" >nul 2>&1
if errorlevel 1 (
    if "!FORCE_SERVICE_KEYS!"=="1" (
        reg add "!_hive!\ControlSet!_cs!\Services\%1" /v Start /t REG_DWORD /d 0 /f >nul
        echo %1 : key created with Start=0
    ) else (
        echo %1 : service key not present, skipped. Set FORCE_SERVICE_KEYS=1 to create it.
    )
    exit /b 0
)
reg add "!_hive!\ControlSet!_cs!\Services\%1" /v Start /t REG_DWORD /d 0 /f >nul
if errorlevel 1 (
    echo %1 : could not set Start=0
    exit /b 1
)
echo %1 : Start=0
call :log "service %1 Start=0"
exit /b 0

:s_services
call :chk_target || exit /b 1
if not exist "!TARGET!\Windows\System32\config\SYSTEM" (
    echo No Windows on !TARGET!. Apply the image first.
    exit /b 1
)
set "_hive=HKLM\WINX_SYS"
reg load !_hive! "!TARGET!\Windows\System32\config\SYSTEM" >nul
if errorlevel 1 (
    echo Could not load the offline SYSTEM hive.
    exit /b 1
)
set "_cur="
for /f "tokens=3" %%C in ('reg query !_hive!\Select /v Current ^| findstr /i /c:"Current"') do set "_cur=%%C"
if not defined _cur (
    echo Could not read Select\Current.
    call :unload_hive !_hive!
    exit /b 1
)
set /a "_curn=!_cur!" >nul
set "_cs=00!_curn!"
set "_cs=!_cs:~-3!"
echo Using ControlSet!_cs!
set "_svcfail=0"
for %%S in (!BOOT_SERVICES!) do (
    call :set_service %%S
    if errorlevel 1 set "_svcfail=1"
)
call :unload_hive !_hive!
if "!_svcfail!"=="1" exit /b 1
exit /b 0

rem ============================================================================
rem 9  BCDBoot + test signing
rem ============================================================================
:s_boot
call :chk_target || exit /b 1
if not exist "!TARGET!\Windows\System32\winload.efi" (
    echo winload.efi not found on !TARGET!. Apply the image first.
    exit /b 1
)
set "_bv=!BOOT_VOL!"
if not defined _bv set "_bv=!TARGET!"
set "_bv=!_bv:~0,1!:"
if not exist "!_bv!\" (
    echo Boot volume !_bv! was not found.
    exit /b 1
)
call :calc_pfx
echo The Switch UEFI loads \EFI\Microsoft\Boot\bootmgfw.efi. Boot files go to !_bv!\EFI\Microsoft\Boot
if defined _pfx echo BOOT_PREFIX is set: the finished boot files are then copied to !_bv!\!_pfx!\EFI\Microsoft\Boot
echo Run this in the same partition view the Switch uses, or the BCD will point at the wrong volume.
call :confirm "Create boot files on !_bv!" || exit /b 1
set "_bcd=!_bv!\EFI\Microsoft\Boot\BCD"
rem Every run keeps its own numbered copy (.winx-bak = the very first one, .winx-bak.N = each run).
call :bak_file "!_bcd!"
call :bak_file "!_bv!\EFI\Microsoft\Boot\bootmgfw.efi"
call :bak_file "!_bv!\!_lrel!"
if defined _pfx call :bak_file "!_bv!\!_pfx!\EFI\Microsoft\Boot\BCD"
if defined _pfx call :bak_file "!_bv!\!_pfx!\EFI\Microsoft\Boot\bootmgfw.efi"
rem The Rescue files must come out of this step exactly as they went in.
call :rescue_find
call :rescue_snap "%LOGDIR%\rescue-before.txt"
call :log "bcdboot !TARGET!\Windows /s !_bv! /f UEFI"
bcdboot !TARGET!\Windows /s !_bv! /f UEFI
if errorlevel 1 (
    echo BCDBoot failed.
    exit /b 1
)
call :rescue_snap "%LOGDIR%\rescue-after.txt"
if defined RESCUE_VOL (
    fc "%LOGDIR%\rescue-before.txt" "%LOGDIR%\rescue-after.txt" >nul 2>&1
    if errorlevel 1 (
        echo ERROR: the Rescue files on !RESCUE_VOL! changed during this step. Restore them before you go on.
        call :log "RESCUE FILES CHANGED during item 9"
        exit /b 1
    )
)
if "!TESTSIGNING!"=="1" (
    bcdedit /store "!_bcd!" /set {default} testsigning on
    if errorlevel 1 (
        echo bcdedit testsigning failed.
        exit /b 1
    )
    rem The recovery entry that Windows creates later inherits this, so WinRE loads the test drivers too.
    bcdedit /store "!_bcd!" /set {bootloadersettings} testsigning on
    if errorlevel 1 (
        echo WARNING: could not set test signing for the recovery entry.
        call :log "WARNING bootloadersettings testsigning failed"
    )
)
if defined _pfx (
    set "_nb=!_bv!\!_pfx!\EFI\Microsoft\Boot"
    if not exist "!_nb!\" mkdir "!_nb!"
    rem Copy only. The classic \EFI\Microsoft\Boot written by bcdboot is left in place.
    rem Skip the .winx-bak* backups: they are not needed for booting and only bloat the SD card.
    set "_xl=!TEMP!\winx-xcopy-exclude.txt"
    >"!_xl!" echo .winx-bak
    xcopy "!_bv!\EFI\Microsoft\Boot" "!_nb!" /E /I /Y /H /R /Q /EXCLUDE:!_xl! >nul
    set "_xrc=!errorlevel!"
    del "!_xl!" >nul 2>&1
    if not "!_xrc!"=="0" (
        echo Could not copy the boot files to !_nb!.
        exit /b 1
    )
    bcdedit /store "!_nb!\BCD" /set {bootmgr} path "\!_pfx!\EFI\Microsoft\Boot\bootmgfw.efi" >nul 2>&1
    if errorlevel 1 (
        echo WARNING: could not set the {bootmgr} path in !_nb!\BCD.
        call :log "WARNING bootmgr path not set in !_nb!\BCD"
    )
    set "_bcd=!_nb!\BCD"
    call :log "boot files !_bv!\EFI\Microsoft\Boot -> !_nb!"
    echo Boot files copied to !_nb!
    echo NOTE: this BCD is a COPY. After any later bcdedit or Windows change to \EFI\Microsoft\Boot\BCD,
    echo       run Sync-SwitchrootBcd.cmd so the copy used at boot is updated too.
)
if defined SD_LOADER (
    if not exist "!SD_LOADER!" (
        echo SD_LOADER not found: !SD_LOADER!
        exit /b 1
    )
    for %%D in ("!_bv!\!_lrel!") do if not exist "%%~dpD" mkdir "%%~dpD"
    copy /y "!SD_LOADER!" "!_bv!\!_lrel!" >nul
    if errorlevel 1 (
        echo Could not copy the SD loader.
        exit /b 1
    )
    echo SD loader installed as !_bv!\!_lrel!
    call :log "sd loader !SD_LOADER! -> !_bv!\!_lrel!"
)
bcdedit /store "!_bcd!" /enum {default} >"%LOGDIR%\bcd-default.txt" 2>&1
type "%LOGDIR%\bcd-default.txt"
type "%LOGDIR%\bcd-default.txt" >>"%LOG%"
echo.
echo Check that the loader uses \Windows\system32\winload.efi and that device and osdevice
echo resolve to the Windows volume.
exit /b 0

rem ============================================================================
rem A  verify
rem ============================================================================
:chk_file
if exist "%~1" (
    echo [ok]      %~1
) else (
    echo [MISSING] %~1
    set "_bad=1"
)
exit /b 0

:s_verify
call :chk_target || exit /b 1
set "_bad=0"
set "_bv=!BOOT_VOL!"
if not defined _bv set "_bv=!TARGET!"
set "_bv=!_bv:~0,1!:"
call :chk_file "!TARGET!\Windows\System32\winload.efi"
call :chk_file "!TARGET!\Windows\System32\ntoskrnl.exe"
call :chk_file "!TARGET!\Windows\System32\config\SYSTEM"
call :chk_file "!TARGET!\Windows\System32\config\SOFTWARE"
call :chk_file "!_bv!\EFI\Microsoft\Boot\bootmgfw.efi"
call :chk_file "!_bv!\EFI\Microsoft\Boot\BCD"
call :calc_pfx
if defined _pfx call :chk_file "!_bv!\!_pfx!\EFI\Microsoft\Boot\bootmgfw.efi"
if defined _pfx call :chk_file "!_bv!\!_pfx!\EFI\Microsoft\Boot\BCD"
if defined SD_LOADER call :chk_file "!_bv!\!_lrel!"
call :rescue_check
set "_rc2=!errorlevel!"
if "!_rc2!"=="1" set "_bad=1"
if "!_rc2!"=="2" if "!REQUIRE_RESCUE!"=="1" set "_bad=1"
if "!TESTSIGNING!"=="1" (
    bcdedit /store "!_bv!\EFI\Microsoft\Boot\BCD" /enum {default} 2>nul | findstr /i /c:"testsigning" | findstr /i /c:"Yes" >nul
    if errorlevel 1 (
        echo [MISSING] testsigning is not on in the BCD
        set "_bad=1"
    ) else (
        echo [ok]      testsigning on
    )
)
reg query HKLM\WINX_SW >nul 2>&1
if not errorlevel 1 (
    echo [WARN]    HKLM\WINX_SW is still loaded
    set "_bad=1"
)
reg query HKLM\WINX_SYS >nul 2>&1
if not errorlevel 1 (
    echo [WARN]    HKLM\WINX_SYS is still loaded
    set "_bad=1"
)
if "!_bad!"=="0" (
    echo RESULT: PASS
    call :log "verify PASS"
) else (
    echo RESULT: FAIL - see the lines marked above
    call :log "verify FAIL"
)
exit /b !_bad!

rem ============================================================================
rem R  everything
rem ============================================================================
:run_all
set "_step="
call :chk_target || goto run_fail
set "_step=5 image"
call :s_image || goto run_fail
set "_step=6 certificate"
call :s_cert || goto run_fail
set "_step=7 drivers"
call :s_drivers || goto run_fail
set "_step=W recovery image"
call :s_winre || goto run_fail
set "_step=8 services"
call :s_services || goto run_fail
set "_step=9 boot files"
call :s_boot || goto run_fail
set "_step=A verify"
call :s_verify || goto run_fail
set "_step=H finish"
call :s_final || goto run_fail
echo.
echo All steps finished. Shut WinPE down cleanly before removing the card.
exit /b 0

:run_fail
echo.
echo Stopped at step !_step!. Fix the cause, then run that step again from the menu.
call :log "stopped at step !_step!"
exit /b 1

rem ============================================================================
rem S  save log
rem ============================================================================
:s_savelog
if not defined WINX_VOL call :find_data
if not defined WINX_VOL (
    echo No volume with WINX_INSTALL_HERE.txt. The log stays in %LOG%
    exit /b 1
)
copy /y "%LOG%" "%WINX_VOL%\winx-install.log" >nul 2>&1
if errorlevel 1 (
    echo Could not write to %WINX_VOL%. The log stays in %LOG%
    exit /b 1
)
echo Log copied to %WINX_VOL%\winx-install.log
rem A numbered copy that later sessions never overwrite.
if not exist "%WINX_VOL%\winx-install\logs\" mkdir "%WINX_VOL%\winx-install\logs" >nul 2>&1
set "_ln=1"
:savelog_next
if exist "%WINX_VOL%\winx-install\logs\install-!_ln!.log" (
    set /a _ln+=1
    goto savelog_next
)
copy /y "%LOG%" "%WINX_VOL%\winx-install\logs\install-!_ln!.log" >nul 2>&1
if not errorlevel 1 echo Also saved as %WINX_VOL%\winx-install\logs\install-!_ln!.log
exit /b 0

rem ============================================================================
rem Rescue protection helpers
rem ============================================================================
rem Sets _pfx (BOOT_PREFIX without leading/trailing backslash; empty = classic layout) and _lrel (loader path).
:calc_pfx
set "_pfx=!BOOT_PREFIX!"
set "_lrel=EFI\Boot\bootaa64.efi"
if not defined _pfx exit /b 0
if "!_pfx:~0,1!"=="\" set "_pfx=!_pfx:~1!"
if not defined _pfx exit /b 0
if "!_pfx:~-1!"=="\" set "_pfx=!_pfx:~0,-1!"
if defined _pfx set "_lrel=!_pfx!\EFI\BOOT\BOOTAA64.EFI"
exit /b 0

:bak_file
rem %1 = file. .winx-bak keeps the first copy; .winx-bak.N is a new copy on every run.
if not exist "%~1" exit /b 0
if not exist "%~1.winx-bak" copy /y "%~1" "%~1.winx-bak" >nul
set "_bn=1"
:bak_next
if exist "%~1.winx-bak.!_bn!" (
    set /a _bn+=1
    goto bak_next
)
copy /y "%~1" "%~1.winx-bak.!_bn!" >nul
call :log "backup %~1 -> .winx-bak.!_bn!"
exit /b 0

:rescue_find
rem Sets RESCUE_VOL to the volume that holds \SwitchRescue\RESCUE.ID (empty when none).
set "RESCUE_VOL="
for %%D in (D E F G H I J K L M N O P Q R S T U V W Y Z C) do (
    if not defined RESCUE_VOL if exist "%%D:\SwitchRescue\RESCUE.ID" set "RESCUE_VOL=%%D:"
)
exit /b 0

:rescue_snap
rem %1 = output file. Size and time of every Rescue file. Cheap change detector for item 9.
> "%~1" echo snapshot
if not defined RESCUE_VOL exit /b 0
for %%P in ("EFI\SwitchRescue" "SwitchRescue" "switchroot\switchwoa-rescue" "sources" "boot") do (
    if exist "!RESCUE_VOL!\%%~P\" dir /s /a-d /-c /o:n "!RESCUE_VOL!\%%~P" 2>nul | findstr /v /i /c:"Volume" /c:"Directory of" /c:"bytes free" /c:"Dir(s)" >> "%~1"
)
exit /b 0

:rescue_check
rem Returns 0 = ok, 1 = a Rescue file is missing or differs from MANIFEST.sha256, 2 = no Rescue on the card.
call :rescue_find
if not defined RESCUE_VOL (
    echo [none]    no Rescue volume found - set REQUIRE_RESCUE=1 to make this a failure
    exit /b 2
)
echo [ok]      Rescue volume !RESCUE_VOL!
set "_rbad=0"
for %%F in ("SwitchRescue\MANIFEST.sha256" "EFI\SwitchRescue\bootmgfw.efi" "switchroot\switchwoa-rescue\MEDIA.ID") do (
    if exist "!RESCUE_VOL!\%%~F" (echo [ok]      !RESCUE_VOL!\%%~F) else (echo [MISSING] !RESCUE_VOL!\%%~F& set "_rbad=1")
)
where certutil >nul 2>&1
if errorlevel 1 (
    echo [WARN]    certutil is not in this WinPE - Rescue hashes were not checked
    exit /b !_rbad!
)
if not exist "!RESCUE_VOL!\SwitchRescue\MANIFEST.sha256" exit /b 1
for /f "usebackq eol=# tokens=1,*" %%A in ("!RESCUE_VOL!\SwitchRescue\MANIFEST.sha256") do (
    set "_p=%%B"
    if "!_p:~0,1!"=="*" set "_p=!_p:~1!"
    set "_p=!_p:/=\!"
    if not exist "!RESCUE_VOL!\!_p!" (
        echo [MISSING] !_p!
        set "_rbad=1"
    ) else (
        set "_h="
        for /f "skip=1 tokens=* delims=" %%H in ('certutil -hashfile "!RESCUE_VOL!\!_p!" SHA256 ^| findstr /v /i "certutil"') do if not defined _h set "_h=%%H"
        set "_h=!_h: =!"
        if /i "!_h!"=="%%A" (echo [ok]      sha256 !_p!) else (echo [DIFFERS] sha256 !_p!& set "_rbad=1")
    )
)
exit /b !_rbad!

rem ============================================================================
rem H  finish: checkpoint + first-boot state flags + deployed.flag
rem ============================================================================
:s_final
call :chk_target || exit /b 1
if not defined WINX_DATA call :find_data
if not defined WINX_DATA (
    echo H needs the card data folder (winx-install\ next to WINX_INSTALL_HERE.txt) for the checkpoint.
    exit /b 1
)
echo H runs A first. It only writes deployed.flag when A passes.
call :s_verify || (echo A did not pass. Nothing was written.& exit /b 1)
set "_bv=!BOOT_VOL!"
if not defined _bv set "_bv=!TARGET!"
set "_bv=!_bv:~0,1!:"
set "_cn=1"
:ckpt_next
if exist "!WINX_DATA!\checkpoints\!_cn!\" (
    set /a _cn+=1
    goto ckpt_next
)
set "_ck=!WINX_DATA!\checkpoints\!_cn!"
mkdir "!_ck!" >nul 2>&1
copy /y "!TARGET!\Windows\System32\config\SYSTEM" "!_ck!\SYSTEM" >nul || (echo Could not copy SYSTEM.& exit /b 1)
copy /y "!TARGET!\Windows\System32\config\SOFTWARE" "!_ck!\SOFTWARE" >nul || (echo Could not copy SOFTWARE.& exit /b 1)
copy /y "!_bv!\EFI\Microsoft\Boot\BCD" "!_ck!\BCD" >nul || (echo Could not copy BCD.& exit /b 1)
bcdedit /store "!_ck!\BCD" /enum all /v >"!_ck!\bcd-enum.txt" 2>&1
(echo checkpoint !_cn!& echo target=!TARGET!& echo bootvol=!_bv!& echo time=%date% %time%)>"!_ck!\INFO.txt"
call :log "checkpoint !_cn! -> !_ck!"
echo Checkpoint !_cn! saved in !_ck!

rem State flags. Older flags belong to an earlier deployment, so they go.
set "_st=!TARGET!\SwitchWOA\state"
if not exist "!_st!\" mkdir "!_st!" >nul 2>&1
del /q "!_st!\*.flag" "!_st!\*.start" "!_st!\*.done" >nul 2>&1

rem First-boot hooks. Existing files are never overwritten.
if exist "!TARGET!\Windows\Panther\unattend.xml" (
    echo [WARN] !TARGET!\Windows\Panther\unattend.xml exists - specialize flags were NOT added.
    call :log "unattend exists, specialize flags skipped"
) else (
    if not exist "!TARGET!\Windows\Panther\" mkdir "!TARGET!\Windows\Panther" >nul 2>&1
    call :find_tpl SwitchWOA-unattend.xml _tpl
    if defined _tpl (
        copy /y "!_tpl!" "!TARGET!\Windows\Panther\unattend.xml" >nul && echo unattend.xml written: specialize.start / specialize.done
    ) else (
        echo [WARN] SwitchWOA-unattend.xml was not found next to the installer.
    )
)
if exist "!TARGET!\Windows\Setup\Scripts\SetupComplete.cmd" (
    echo [WARN] SetupComplete.cmd exists - oobe.done and the healthy task were NOT added.
    call :log "SetupComplete exists, skipped"
) else (
    if not exist "!TARGET!\Windows\Setup\Scripts\" mkdir "!TARGET!\Windows\Setup\Scripts" >nul 2>&1
    call :find_tpl SwitchWOA-SetupComplete.cmd _tpl
    if defined _tpl (
        copy /y "!_tpl!" "!TARGET!\Windows\Setup\Scripts\SetupComplete.cmd" >nul && echo SetupComplete.cmd written: oobe.done + healthy task
    ) else (
        echo [WARN] SwitchWOA-SetupComplete.cmd was not found next to the installer.
    )
)
(echo deployed %date% %time%)>"!_st!\deployed.flag"
call :log "deployed.flag written"
echo deployed.flag written in !_st!
exit /b 0

:find_tpl
rem %1 = template file name, %2 = variable that receives its path (card data folder first)
set "%~2="
if defined WINX_DATA if exist "!WINX_DATA!\%~1" set "%~2=!WINX_DATA!\%~1"
if not defined %~2 if exist "%SELF%\%~1" set "%~2=%SELF%\%~1"
if not defined %~2 if exist "%WINX_BUILTIN%\%~1" set "%~2=%WINX_BUILTIN%\%~1"
exit /b 0
