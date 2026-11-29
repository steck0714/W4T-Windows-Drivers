<#
.SYNOPSIS
  Build an ARM64 WinPE that starts the WinX manual installer.
  Run on a PC with the Windows ADK and its WinPE add-on, in an elevated PowerShell.

.DESCRIPTION
  1. copype arm64 <OutDir>
  2. mount media\sources\boot.wim
  3. install startnet-install.cmd as System32\startnet.cmd and the installer files
     under System32\winx\
  4. optionally add signed driver packages (-Drivers) and ADK packages (-Package)
  5. unmount with commit (or discard on any error)
  6. optionally write an ISO (-IsoPath) or a USB / SD media (-MediaDrive)
  7. optionally prepare the card data folder (-DataDrive): marker file, sample ini

  Use ADK/WinPE for Windows 10 ARM64 or an older Windows 11 build (22000 / 22621 / 22631).
  24H2 and newer do not boot on the Cortex-A57 (ARMv8.0) of the Switch.

.EXAMPLE
  .\Build-WinxPE.ps1 -OutDir C:\WinPE_arm64_winx -Drivers D:\Stage6Kit\nvtsdhc -DataDrive F:

.NOTES
  The Switch does not boot the media this script writes by itself. The WinX boot path
  uses a RAM-disk BCD that points at sources\*.wim on the card (see docs/hdh001-lab/README.md).
  Take media\sources\boot.wim from -OutDir and place it where that BCD expects it.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$OutDir,
    [string[]]$Drivers = @(),
    [switch]$ForceUnsigned,
    [string[]]$Package = @(),
    [string]$IsoPath,
    [string]$MediaDrive,
    [string]$DataDrive,
    [string]$AdkRoot = "${env:ProgramFiles(x86)}\Windows Kits\10\Assessment and Deployment Kit"
)

$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path

function Assert-Native([string]$what) {
    if ($LASTEXITCODE -ne 0) { throw "$what failed (exit code $LASTEXITCODE)." }
}

$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $isAdmin) { throw 'Run this from an elevated (Administrator) PowerShell.' }

$dandi = Join-Path $AdkRoot 'Deployment Tools\DandISetEnv.bat'
if (-not (Test-Path $dandi)) { throw "ADK Deployment and Imaging Tools not found: $dandi. Install the ADK and the WinPE add-on, or pass -AdkRoot." }
$ocRoot = Join-Path $AdkRoot 'Windows Preinstallation Environment\arm64\WinPE_OCs'
if (-not (Test-Path (Split-Path $ocRoot))) { throw 'The ADK WinPE add-on (arm64) is not installed.' }

foreach ($f in 'startnet-install.cmd', 'Winx-Install.cmd', 'winx-install.sample.ini') {
    if (-not (Test-Path (Join-Path $here $f))) { throw "Missing installer file next to this script: $f" }
}
if (Test-Path $OutDir) { throw "$OutDir already exists. copype needs a new folder." }

function Invoke-Adk([string]$commandLine) {
    # DandISetEnv.bat sets PATH and the environment that copype / MakeWinPEMedia need.
    & cmd.exe /c "`"$dandi`" && $commandLine"
    Assert-Native $commandLine
}

Write-Host "== copype arm64 $OutDir"
Invoke-Adk "copype arm64 `"$OutDir`""

$wim = Join-Path $OutDir 'media\sources\boot.wim'
$mount = Join-Path $OutDir 'mount'
if (-not (Test-Path $wim)) { throw "boot.wim not found at $wim" }

$mounted = $false
try {
    Write-Host '== mount boot.wim'
    & dism.exe /Mount-Image /ImageFile:"$wim" /Index:1 /MountDir:"$mount"
    Assert-Native 'dism /Mount-Image'
    $mounted = $true

    foreach ($pkg in $Package) {
        $cab = if (Test-Path $pkg) { $pkg } else { Join-Path $ocRoot $pkg }
        Write-Host "== add package $cab"
        & dism.exe /Image:"$mount" /Add-Package /PackagePath:"$cab"
        Assert-Native "dism /Add-Package $pkg"
    }

    foreach ($d in $Drivers) {
        if (-not (Test-Path $d)) { throw "Driver path not found: $d" }
        Write-Host "== add driver $d"
        $args2 = @("/Image:$mount", '/Add-Driver', "/Driver:$d", '/Recurse')
        if ($ForceUnsigned) { $args2 += '/ForceUnsigned' }
        & dism.exe @args2
        Assert-Native "dism /Add-Driver $d"
    }

    Write-Host '== install the WinX installer files'
    $sys32 = Join-Path $mount 'Windows\System32'
    $winxDir = Join-Path $sys32 'winx'
    New-Item -ItemType Directory -Force $winxDir | Out-Null
    $orig = Join-Path $sys32 'startnet.cmd'
    if ((Test-Path $orig) -and -not (Test-Path (Join-Path $winxDir 'startnet-adk-original.cmd'))) {
        Copy-Item $orig (Join-Path $winxDir 'startnet-adk-original.cmd')
    }
    Copy-Item (Join-Path $here 'startnet-install.cmd') $orig -Force
    Copy-Item (Join-Path $here 'Winx-Install.cmd') $winxDir -Force
    Copy-Item (Join-Path $here 'winx-install.sample.ini') $winxDir -Force
    # The USB / controller report from the earlier test plan, kept as a separate script.
    $usbTest = Join-Path $here '..\startnet.cmd'
    if (Test-Path $usbTest) { Copy-Item $usbTest (Join-Path $winxDir 'startnet-usbtest.cmd') -Force }

    Write-Host '== unmount (commit)'
    & dism.exe /Unmount-Image /MountDir:"$mount" /Commit
    Assert-Native 'dism /Unmount-Image /Commit'
    $mounted = $false
}
finally {
    if ($mounted) {
        Write-Warning 'Something failed. Discarding the mounted image.'
        & dism.exe /Unmount-Image /MountDir:"$mount" /Discard | Out-Null
    }
}

if ($IsoPath) {
    Write-Host "== MakeWinPEMedia /ISO $IsoPath"
    Invoke-Adk "MakeWinPEMedia /ISO `"$OutDir`" `"$IsoPath`""
}
if ($MediaDrive) {
    $drv = $MediaDrive.TrimEnd('\', ':') + ':'
    Write-Host "== MakeWinPEMedia /UFD $drv  (this ERASES $drv)"
    $answer = Read-Host "Type the drive letter $drv again to erase and write the media"
    if ($answer.TrimEnd('\', ':') + ':' -ne $drv) { throw 'Letter mismatch. Media not written.' }
    Invoke-Adk "MakeWinPEMedia /UFD `"$OutDir`" $drv"
}
if ($DataDrive) {
    $drv = $DataDrive.TrimEnd('\', ':') + ':'
    if (-not (Test-Path "$drv\")) { throw "Data drive $drv not found." }
    Write-Host "== prepare $drv\winx-install"
    $data = "$drv\winx-install"
    New-Item -ItemType Directory -Force $data | Out-Null
    if (-not (Test-Path "$drv\WINX_INSTALL_HERE.txt")) { New-Item -ItemType File "$drv\WINX_INSTALL_HERE.txt" | Out-Null }
    if (-not (Test-Path "$data\winx-install.ini")) { Copy-Item (Join-Path $here 'winx-install.sample.ini') "$data\winx-install.ini" }
    Write-Host "   Put install.wim / install.esd, Stage6Kit\ and the test .cer into $data (or set IMAGE= and KIT= in the ini)."
}

Write-Host ''
Write-Host "Done. boot.wim: $wim"
