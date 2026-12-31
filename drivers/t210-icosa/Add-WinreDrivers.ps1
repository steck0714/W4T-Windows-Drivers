# W4T-CREDIT: written for W4T-Windows-Drivers (2026-12-31). SPDX-License-Identifier: GPL-2.0-only
# Add-WinreDrivers.ps1  (ADMIN PowerShell on the Switch itself; NOT TESTED ON HARDWARE)
# Puts the storage and input drivers and the test certificate into WinRE, so that the recovery
# menu can see the Windows on the SD card instead of offering only "UEFI settings" and "Turn off".
# usage (from a folder that holds the repository's build\HAC-001):
#   powershell -ExecutionPolicy Bypass -File .\Add-WinreDrivers.ps1 -Build C:\path\build\HAC-001
param([Parameter(Mandatory = $true)][string]$Build)
$ErrorActionPreference = 'Stop'

function Run([string]$exe, [string[]]$arguments) {
    & $exe @arguments
    if ($LASTEXITCODE -ne 0) { throw "$exe $($arguments -join ' ') failed ($LASTEXITCODE)" }
}

$id = [Security.Principal.WindowsIdentity]::GetCurrent()
if (-not ([Security.Principal.WindowsPrincipal]$id).IsInRole('Administrators')) { throw 'run as administrator' }
$cer = Join-Path $Build 'SwitchWOA-Test.cer'
if (-not (Test-Path $cer)) { throw "missing $cer" }
$drivers = @('Switch-Sd', 'Switch-Stage1', 'Switch-Stage3', 'Switch-Touch', 'Switch-PowerButton', 'Switch-Joy') |
    ForEach-Object { Join-Path $Build "drivers\$_" }
foreach ($d in $drivers) { if (-not (Test-Path $d)) { throw "missing $d" } }
$offlineCert = Join-Path $PSScriptRoot 'add-cert-offline.ps1'
if (-not (Test-Path $offlineCert)) { throw "missing $offlineCert" }

$wim = Join-Path $env:SystemRoot 'System32\Recovery\Winre.wim'
$mount = Join-Path $env:SystemDrive 'winre-mount'
$backup = Join-Path $env:SystemDrive 'winre-backup.wim'

# Disabling WinRE brings Winre.wim back to System32\Recovery, where it can be serviced.
Run reagentc.exe @('/disable')
$mounted = $false
$hive = $false
try {
    if (-not (Test-Path $wim)) { throw "no $wim (this Windows has no recovery image)" }
    if (-not (Test-Path $backup)) { Copy-Item -Force $wim $backup }
    New-Item -ItemType Directory -Force -Path $mount | Out-Null
    Run dism.exe @('/Mount-Image', "/ImageFile:$wim", '/Index:1', "/MountDir:$mount")
    $mounted = $true
    foreach ($d in $drivers) { Run dism.exe @("/Image:$mount", '/Add-Driver', "/Driver:$d", '/Recurse') }
    Run reg.exe @('load', 'HKLM\SWOARE', "$mount\Windows\System32\config\SOFTWARE")
    $hive = $true
    & $offlineCert -Cer $cer -Hive SWOARE
    Run reg.exe @('unload', 'HKLM\SWOARE')
    $hive = $false
    Run dism.exe @('/Unmount-Image', "/MountDir:$mount", '/Commit')
    $mounted = $false
}
finally {
    if ($hive) { & reg.exe unload HKLM\SWOARE }
    if ($mounted) { & dism.exe /Unmount-Image "/MountDir:$mount" /Discard }
    & reagentc.exe /enable
}

# The recovery boot entry needs test signing too, or WinRE rejects the drivers.
$info = (& reagentc.exe /info) -join "`n"
$guid = [regex]::Match($info, '[0-9a-fA-F]{8}(-[0-9a-fA-F]{4}){3}-[0-9a-fA-F]{12}').Value
if (-not $guid -or $guid -eq '00000000-0000-0000-0000-000000000000') {
    throw 'WinRE was not enabled again; check "reagentc /info"'
}
Run bcdedit.exe @('/set', "{$guid}", 'testsigning', 'on')
Write-Host "done. Original image: $backup"
