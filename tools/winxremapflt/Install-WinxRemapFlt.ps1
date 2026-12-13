# SPDX-License-Identifier: GPL-2.0-only
# Put WinxRemapFlt into an OFFLINE Windows (SD card in a PC), or take it out again. Run in an administrator PowerShell.
#   .\Install-WinxRemapFlt.ps1 -Windows E:
#   .\Install-WinxRemapFlt.ps1 -Windows E: -Uninstall
# ASCII only: Windows PowerShell 5.1 reads a script without BOM in the ANSI code page.
param([Parameter(Mandatory)][string]$Windows, [switch]$Uninstall)
$ErrorActionPreference = 'Stop'

$root   = $Windows.TrimEnd('\')
$hive   = "$root\Windows\System32\config\SYSTEM"
$target = "$root\Windows\System32\drivers\WinxRemapFlt.sys"
$source = Join-Path $PSScriptRoot 'WinxRemapFlt.sys'
if (-not (Test-Path $hive)) { throw "no Windows on $root" }
if ($root -ieq $env:SystemDrive) { throw "$root is the Windows of this PC. Point -Windows at the SD card." }
if (-not $Uninstall -and -not (Test-Path $source)) { throw "WinxRemapFlt.sys must be next to this script" }

function Invoke-Reg { & reg.exe @args | Out-Null; if ($LASTEXITCODE) { throw "reg $($args -join ' ') failed" } }

if (-not (Test-Path "$hive.before-winxremap")) { Copy-Item $hive "$hive.before-winxremap" }
Invoke-Reg load HKLM\WinxSys $hive
try {
    & reg.exe query HKLM\WinxSys\Select /v Current | Out-String | ForEach-Object {
        if ($_ -notmatch 'Current\s+REG_DWORD\s+0x([0-9a-fA-F]+)') { throw 'no Select\Current in this hive' }
        $script:set = 'ControlSet{0:d3}' -f [Convert]::ToInt32($Matches[1], 16)
    }
    $services = "HKLM\WinxSys\$set\Services"
    $key = "$services\WinxRemapFlt"
    if ($Uninstall) {
        & reg.exe query $key 2>&1 | Out-Null
        if (-not $LASTEXITCODE) { Invoke-Reg delete $key /f }
    } else {
        & reg.exe query "$services\FltMgr" 2>&1 | Out-Null
        if ($LASTEXITCODE) { throw 'this Windows has no FltMgr service' }
        Copy-Item $source $target -Force
        Invoke-Reg add $key /v Type /t REG_DWORD /d 2 /f
        Invoke-Reg add $key /v Start /t REG_DWORD /d 0 /f
        Invoke-Reg add $key /v ErrorControl /t REG_DWORD /d 1 /f
        Invoke-Reg add $key /v ImagePath /t REG_EXPAND_SZ /d system32\drivers\WinxRemapFlt.sys /f
        Invoke-Reg add $key /v Group /t REG_SZ /d "FSFilter Virtualization" /f
        Invoke-Reg add $key /v DependOnService /t REG_MULTI_SZ /d FltMgr /f
        Invoke-Reg add "$key\Instances" /v DefaultInstance /t REG_SZ /d WinxRemapFlt /f
        Invoke-Reg add "$key\Instances\WinxRemapFlt" /v Altitude /t REG_SZ /d 135555.5 /f
        Invoke-Reg add "$key\Instances\WinxRemapFlt" /v Flags /t REG_DWORD /d 0 /f
    }
} finally {
    [gc]::Collect(); [gc]::WaitForPendingFinalizers()
    Invoke-Reg unload HKLM\WinxSys
}
if ($Uninstall) { if (Test-Path $target) { Remove-Item $target -Force }; "removed from $root" }
else { "installed into $root ($set). Undo: run again with -Uninstall" }
