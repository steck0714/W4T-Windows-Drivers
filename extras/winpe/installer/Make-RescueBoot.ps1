<#
.SYNOPSIS
  Rescue (WinPE) の起動ファイルを SD カードの FAT32 側に作る。
  Make the Rescue boot files on the FAT32 side of the card: boot manager, a private RAM-disk BCD, rescue.sdi,
  and (optionally) the frozen bl31 / bl33.

.DESCRIPTION
  Run this on a Windows PC (elevated PowerShell) AFTER  Build-WinxPE.ps1 -OutDir <dir> -Rescue -Drivers <SD driver>
  (without -DataDrive). That run makes <dir>\media with the serviced boot.wim; this script puts everything on
  the card, so it is the single step that writes the card and the manifest.

  What it does (all on the card, nothing on the PC):
    1. EFI\SwitchRescue\      boot manager (bootmgfw.efi), fonts and resources copied from the ADK media
    2. EFI\SwitchRescue\BCD   the ADK media's BCD, copied, then edited with bcdedit /store:
                                device / osdevice = ramdisk=[boot]\sources\rescue.wim,{ramdiskoptions}
                                {ramdiskoptions} ramdisksdidevice = boot, ramdisksdipath = \boot\rescue.sdi
                                testsigning on (the Rescue WinPE carries a test-signed SD driver)
    3. boot\rescue.sdi        a copy of the ADK boot.sdi, under a new name
    4. switchroot\switchwoa-rescue\bl31.bin and bl33.bin   (only with -Bl31/-Bl33 or -UseCurrentBl31Bl33)
    5. sources\rescue.wim (a copy of <Media>\sources\boot.wim), SwitchRescue\RESCUE.ID, Rescue-Menu.cmd,
       switchroot\switchwoa-rescue\MEDIA.ID, and the folders winx-install\logs, backup, checkpoints
    6. SwitchRescue\MANIFEST.sha256 (SHA-256 of every file the Rescue starts from). After this the Rescue is FROZEN.
    7. a report: SwitchRescue\BCD-REPORT.txt (the bcdedit /enum output of the finished BCD)

  It NEVER writes to EFI\Microsoft, EFI\Boot, boot\boot.sdi, or anything under switchroot\switchwoa*\ except
  switchwoa-rescue. If SwitchRescue\MANIFEST.sha256 exists the Rescue is FROZEN and the script stops.

  This recipe follows the Lite WinPE that ruje's lab documented (a private BCD next to the boot manager in its
  own EFI folder, device and osdevice on a RAM disk backed by [boot]\sources\*.wim, the SDI's RAM-disk options
  kept, testsigning on). It was NOT run here: there was no Windows, no bcdedit and no Switch in the place where
  this was written. Read BCD-REPORT.txt after the run and check it by eye.

.PARAMETER DataDrive
  The card's FAT32 volume (hekate / ESP), e.g. F:

.PARAMETER Media
  The WinPE media folder from copype / Build-WinxPE.ps1 (the one that holds sources\boot.wim), e.g.
  C:\WinPE_arm64_winx\media. Use ADK WinPE for Windows 10 ARM64 or Windows 11 22000 / 22621 / 22631.

.PARAMETER Bl31 / Bl33
  Frozen BL31 / BL33 to place in switchroot\switchwoa-rescue\.

.PARAMETER UseCurrentBl31Bl33
  Copy the card's current switchroot\switchwoa\bl31.bin and bl33.bin instead (a snapshot of what runs today).

.PARAMETER NoTestSigning
  Do not turn testsigning on. Only if every driver in your Rescue WIM is production-signed.

.EXAMPLE
  .\Make-RescueBoot.ps1 -DataDrive F: -Media C:\WinPE_arm64_winx\media -UseCurrentBl31Bl33
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$DataDrive,
    [Parameter(Mandatory = $true)][string]$Media,
    [string]$Bl31,
    [string]$Bl33,
    [switch]$UseCurrentBl31Bl33,
    [switch]$NoTestSigning
)

$ErrorActionPreference = 'Stop'

function Assert-Native([string]$what) {
    if ($LASTEXITCODE -ne 0) { throw "$what failed (exit code $LASTEXITCODE)." }
}

$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $isAdmin) { throw 'Run this from an elevated (Administrator) PowerShell. bcdedit needs it.' }
if (-not (Get-Command bcdedit.exe -ErrorAction SilentlyContinue)) { throw 'bcdedit.exe not found.' }

$drv = $DataDrive.TrimEnd('\', ':') + ':'
if (-not (Test-Path "$drv\")) { throw "Data drive $drv not found." }
$Media = $Media.TrimEnd('\')
if (-not (Test-Path "$Media\sources\boot.wim")) { throw "$Media\sources\boot.wim not found. -Media must be the WinPE media folder (copype ... \media)." }

# The card must be the hekate FAT32 volume, not the Windows partition.
if (-not (Test-Path "$drv\bootloader")) {
    Write-Warning "$drv\bootloader does not exist. Is $drv the FAT32 (hekate) volume?"
    $a = Read-Host "Type YES to continue anyway"
    if ($a -ne 'YES') { throw 'Stopped.' }
}

$rdir = "$drv\SwitchRescue"
if (Test-Path "$rdir\MANIFEST.sha256") { throw "$rdir\MANIFEST.sha256 exists: this Rescue is frozen. Use the promote step, not this script." }

$efiDir = "$drv\EFI\SwitchRescue"
$bcd    = "$efiDir\BCD"
$sdiDst = "$drv\boot\rescue.sdi"

# ---- 1. find the pieces in the ADK media
$srcBootDir = "$Media\EFI\Microsoft\Boot"
$srcBcd     = "$srcBootDir\BCD"
if (-not (Test-Path $srcBcd)) { throw "BCD not found: $srcBcd" }

$bootmgr = $null
foreach ($c in "$srcBootDir\bootmgfw.efi", "$Media\EFI\Boot\bootaa64.efi", "$Media\bootmgr.efi") {
    if (Test-Path $c) { $bootmgr = $c; break }
}
if (-not $bootmgr) { throw "No ARM64 boot manager found in $Media (looked for EFI\Microsoft\Boot\bootmgfw.efi, EFI\Boot\bootaa64.efi, bootmgr.efi)." }

$srcSdi = $null
foreach ($c in "$Media\Boot\boot.sdi", "$Media\boot\boot.sdi", "$srcBootDir\boot.sdi") {
    if (Test-Path $c) { $srcSdi = $c; break }
}
if (-not $srcSdi) { throw "boot.sdi not found under $Media\Boot." }

# bl31 / bl33
$srcBl31 = $Bl31; $srcBl33 = $Bl33
if ($UseCurrentBl31Bl33) {
    if (-not $srcBl31) { $srcBl31 = "$drv\switchroot\switchwoa\bl31.bin" }
    if (-not $srcBl33) { $srcBl33 = "$drv\switchroot\switchwoa\bl33.bin" }
}
foreach ($p in $srcBl31, $srcBl33) {
    if ($p -and -not (Test-Path $p)) { throw "Not found: $p" }
}

Write-Host "== Rescue boot files on $drv"
Write-Host "   boot manager : $bootmgr"
Write-Host "   BCD (source) : $srcBcd"
Write-Host "   SDI          : $srcSdi"

# ---- 2. copy (only into EFI\SwitchRescue, boot\rescue.sdi, switchroot\switchwoa-rescue)
New-Item -ItemType Directory -Force $efiDir, "$drv\boot", $rdir | Out-Null
foreach ($item in Get-ChildItem $srcBootDir -Force) {
    if ($item.Name -ieq 'BCD' -or $item.Name -ieq 'BCD.LOG' -or $item.Name -like 'BCD.LOG*' -or $item.Name -ieq 'bootmgfw.efi') { continue }
    Copy-Item $item.FullName $efiDir -Recurse -Force
}
Copy-Item $bootmgr "$efiDir\bootmgfw.efi" -Force
Copy-Item $srcBcd $bcd -Force
Get-Item $bcd -Force | ForEach-Object { $_.Attributes = 'Normal' }
Copy-Item $srcSdi $sdiDst -Force

# ---- 3. edit the private BCD
Write-Host "== bcdedit /store $bcd"
$existing = & bcdedit.exe /store $bcd /enum all 2>&1 | Out-String
if ($LASTEXITCODE -ne 0) { throw "bcdedit cannot read $bcd :`n$existing" }
if ($existing -notmatch '(?i)ramdiskoptions') {
    # An ADK media BCD has this object. If it is missing, make it.
    & bcdedit.exe /store $bcd /create '{ramdiskoptions}' /d 'Ramdisk Options' | Out-Null
    Assert-Native 'bcdedit /create {ramdiskoptions}'
}
& bcdedit.exe /store $bcd /set '{ramdiskoptions}' ramdisksdidevice boot | Out-Null;           Assert-Native 'set ramdisksdidevice'
& bcdedit.exe /store $bcd /set '{ramdiskoptions}' ramdisksdipath '\boot\rescue.sdi' | Out-Null; Assert-Native 'set ramdisksdipath'

$dev = 'ramdisk=[boot]\sources\rescue.wim,{ramdiskoptions}'
& bcdedit.exe /store $bcd /set '{default}' device $dev | Out-Null;   Assert-Native 'set {default} device'
& bcdedit.exe /store $bcd /set '{default}' osdevice $dev | Out-Null; Assert-Native 'set {default} osdevice'
& bcdedit.exe /store $bcd /set '{default}' description 'Switch Rescue (WinPE)' | Out-Null; Assert-Native 'set description'
if (-not $NoTestSigning) {
    & bcdedit.exe /store $bcd /set '{default}' testsigning on | Out-Null; Assert-Native 'set testsigning'
}

# ---- 4. check what is in the BCD now
$report = & bcdedit.exe /store $bcd /enum all 2>&1 | Out-String
[IO.File]::WriteAllText("$rdir\BCD-REPORT.txt", "# bcdedit /store $bcd /enum all  ($(Get-Date -Format s))`r`n$report")
$problems = @()
if ($report -notmatch '(?i)ramdisk=\[boot\]\\sources\\rescue\.wim') { $problems += 'device/osdevice does not point at [boot]\sources\rescue.wim' }
if ($report -notmatch '(?i)\\boot\\rescue\.sdi')                    { $problems += 'ramdisksdipath is not \boot\rescue.sdi' }
if (-not $NoTestSigning -and $report -notmatch '(?i)testsigning\s+Yes') { $problems += 'testsigning is not Yes' }
if ($report -notmatch '(?i)\\windows\\system32\\boot\\winload\.efi') { $problems += 'the loader path is not \windows\system32\boot\winload.efi (the ADK media BCD normally has it; check the report)' }
if ($problems.Count) {
    $problems | ForEach-Object { Write-Warning $_ }
    Write-Warning "Read $rdir\BCD-REPORT.txt before you trust this BCD."
}
else {
    Write-Host '   BCD looks right (device, osdevice, SDI path, testsigning, loader). Still read BCD-REPORT.txt.'
}

# ---- 5. frozen bl31 / bl33
if ($srcBl31 -or $srcBl33) {
    $bdir = "$drv\switchroot\switchwoa-rescue"
    New-Item -ItemType Directory -Force $bdir | Out-Null
    if ($srcBl31) { Copy-Item $srcBl31 "$bdir\bl31.bin" -Force }
    if ($srcBl33) { Copy-Item $srcBl33 "$bdir\bl33.bin" -Force }
    Write-Host "   bl31 / bl33 placed in $bdir"
    if ($UseCurrentBl31Bl33) {
        Write-Host '   NOTE: the current bl33 is the normal build, not the Rescue direct-boot build. It shows its menu;'
        Write-Host '         pick "Rescue (WinPE)" there. See the setup guide for freezing the direct-boot bl33 later.'
    }
}
else {
    Write-Warning 'No bl31 / bl33 placed. Put them in switchroot\switchwoa-rescue\ yourself (or run again with -UseCurrentBl31Bl33).'
}

# ---- 6. WIM, markers, menu script, folders
Write-Host '== rescue.wim, markers, manifest'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
New-Item -ItemType Directory -Force "$drv\sources", "$drv\switchroot\switchwoa-rescue", "$drv\winx-install\logs", "$drv\winx-install\backup", "$drv\winx-install\checkpoints" | Out-Null
Copy-Item "$Media\sources\boot.wim" "$drv\sources\rescue.wim" -Force
if (Test-Path (Join-Path $here 'Rescue-Menu.cmd')) { Copy-Item (Join-Path $here 'Rescue-Menu.cmd') $rdir -Force }
else { Write-Warning 'Rescue-Menu.cmd is not next to this script; it was not copied to SwitchRescue\.' }
[IO.File]::WriteAllText("$rdir\RESCUE.ID", "SWITCH-RESCUE-R1`n")
[IO.File]::WriteAllText("$drv\switchroot\switchwoa-rescue\MEDIA.ID", "SWITCH-RESCUE-R1`n")

# ---- 7. manifest (same list as Build-WinxPE.ps1 -Rescue -DataDrive)
$want = 'EFI\SwitchRescue\bootmgfw.efi', 'EFI\SwitchRescue\BCD', 'boot\rescue.sdi', 'sources\rescue.wim',
        'switchroot\switchwoa-rescue\bl31.bin', 'switchroot\switchwoa-rescue\bl33.bin', 'switchroot\switchwoa-rescue\MEDIA.ID'
$lines = @('# SHA-256  path (relative to the card root). Written ' + (Get-Date -Format s))
$missing = @()
foreach ($rel in $want) {
    $full = Join-Path $drv $rel
    if (Test-Path $full) { $lines += ((Get-FileHash $full -Algorithm SHA256).Hash.ToLower() + '  ' + ($rel -replace '\\', '/')) }
    else { $missing += $rel; Write-Warning "Not on the card, not in the manifest: $rel" }
}
if ($missing.Count) {
    Write-Warning 'The manifest was NOT written, because files are missing. Add them and run this script again.'
}
else {
    [IO.File]::WriteAllLines("$rdir\MANIFEST.sha256", $lines)
    Write-Host "   MANIFEST.sha256 written with $($lines.Count - 1) file(s). The Rescue is now frozen."
}

Write-Host ''
Write-Host 'Next: add the hekate entry (id=SWOARSC) and check on the device. See extras/docs/rescue-setup-ja.md.'
