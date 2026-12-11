@echo off
rem ============================================================================
rem Sync-SwitchrootBcd.cmd  -  keep the BOOT_PREFIX copy of the BCD in step with the classic BCD
rem
rem   Sync-SwitchrootBcd.cmd [BOOT_VOL: [prefix]]
rem     BOOT_VOL  the FAT volume that holds \EFI\Microsoft\Boot (default: the first drive that has <prefix>\EFI\Microsoft\Boot\BCD)
rem     prefix    default switchroot\winx\windows
rem
rem Why: bcdedit and Windows updates change <BOOT_VOL>\EFI\Microsoft\Boot\BCD. Winx-Install.cmd with
rem BOOT_PREFIX only COPIES it to <BOOT_VOL>\<prefix>\EFI\Microsoft\Boot\BCD, so the copy goes stale.
rem This script saves the old copy (BCD.sync-bak.N), copies the classic BCD over it and rewrites the
rem {bootmgr} path to the prefix location. The classic BCD is only read, never written.
rem Not verified on a Switch.
rem ============================================================================
setlocal EnableExtensions EnableDelayedExpansion
set "_bv=%~1"
set "_pfx=%~2"
if not defined _pfx set "_pfx=switchroot\winx\windows"
if "!_pfx:~0,1!"=="\" set "_pfx=!_pfx:~1!"
if "!_pfx:~-1!"=="\" set "_pfx=!_pfx:~0,-1!"
if not defined _bv for %%D in (C D E F G H I J K L M N O P Q R S T U V W Y Z) do if not defined _bv if exist "%%D:\!_pfx!\EFI\Microsoft\Boot\BCD" set "_bv=%%D:"
if not defined _bv (echo No volume with !_pfx!\EFI\Microsoft\Boot\BCD found. Give the drive: Sync-SwitchrootBcd.cmd E: & exit /b 1)
set "_bv=!_bv:~0,1!:"
set "_src=!_bv!\EFI\Microsoft\Boot\BCD"
set "_dstd=!_bv!\!_pfx!\EFI\Microsoft\Boot"
if not exist "!_src!" (echo No !_src!. Nothing to sync. & exit /b 1)
if not exist "!_dstd!\" mkdir "!_dstd!"
if not exist "!_dstd!\BCD" goto do_copy
set "_n=1"
:nextbak
if exist "!_dstd!\BCD.sync-bak.!_n!" (
    set /a _n+=1
    goto nextbak
)
copy /y "!_dstd!\BCD" "!_dstd!\BCD.sync-bak.!_n!" >nul || (echo Could not save the old copy. Nothing changed.& exit /b 1)
echo Old copy saved as !_dstd!\BCD.sync-bak.!_n!
:do_copy
copy /y "!_src!" "!_dstd!\BCD" >nul || (echo Copy failed. & exit /b 1)
bcdedit /store "!_dstd!\BCD" /set {bootmgr} path "\!_pfx!\EFI\Microsoft\Boot\bootmgfw.efi" >nul 2>&1
if errorlevel 1 echo WARNING: could not rewrite the {bootmgr} path. Check with: bcdedit /store "!_dstd!\BCD" /enum {bootmgr}
if exist "!_bv!\EFI\Microsoft\Boot\bootmgfw.efi" copy /y "!_bv!\EFI\Microsoft\Boot\bootmgfw.efi" "!_dstd!\bootmgfw.efi" >nul
echo Synced: !_src! -^> !_dstd!\BCD
exit /b 0
