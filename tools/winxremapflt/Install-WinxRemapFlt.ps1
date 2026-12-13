# SPDX-License-Identifier: GPL-2.0-only
# Put WinxRemapFlt into an OFFLINE Windows (SD card in a PC), or take it out again. Run in an administrator PowerShell.
#   .\Install-WinxRemapFlt.ps1 -Windows E:
#   .\Install-WinxRemapFlt.ps1 -Windows E: -Uninstall
# The driver is test-signed and starts at boot: without "testsigning Yes" that Windows would stop booting (0xc0000428).
# If a BCD store of the card is found and does not say so, nothing is installed; -Force installs anyway.
# ASCII only: Windows PowerShell 5.1 reads a script without BOM in the ANSI code page.
param([Parameter(Mandatory)][string]$Windows, [switch]$Uninstall, [switch]$Force)
$ErrorActionPreference = 'Stop'

$root   = $Windows.TrimEnd('\')
$hive   = "$root\Windows\System32\config\SYSTEM"
$target = "$root\Windows\System32\drivers\WinxRemapFlt.sys"
$source = Join-Path $PSScriptRoot 'WinxRemapFlt.sys'
if (-not (Test-Path $hive)) { throw "no Windows on $root" }
if ($root -ieq $env:SystemDrive) { throw "$root is the Windows of this PC. Point -Windows at the SD card." }
if (-not $Uninstall -and -not (Test-Path $source)) { throw "WinxRemapFlt.sys must be next to this script" }

function Invoke-Reg { & reg.exe @args | Out-Null; if ($LASTEXITCODE) { throw "reg $($args -join ' ') failed" } }

# reg query on a missing key writes to stderr, which Windows PowerShell 5.1 turns into a terminating error; cmd hides it.
function Test-Reg([string]$k) { & cmd.exe /c "reg query `"$k`" >nul 2>&1"; return $LASTEXITCODE -eq 0 }

if (-not $Uninstall) {
    $stores = foreach ($d in (Get-PSDrive -PSProvider FileSystem)) {
        if ($d.Root.TrimEnd('\') -ieq $env:SystemDrive) { continue }
        foreach ($rel in 'switchroot\winx\windows\EFI\Microsoft\Boot\BCD', 'EFI\Microsoft\Boot\BCD') {
            $p = $d.Root + $rel
            if (Test-Path -LiteralPath $p) { $p }
        }
    }
    if (-not $stores) {
        Write-Warning 'No BCD store found on another drive. Make sure the BCD this Windows boots from has testsigning Yes.'
    }
    foreach ($s in $stores) {
        $text = & bcdedit.exe /store $s /enum all | Out-String
        if ($LASTEXITCODE) { Write-Warning "could not read $s" }
        elseif ($text -match '(?im)^testsigning\s+Yes') { "testsigning is on in $s" }
        elseif ($Force) { Write-Warning "testsigning is NOT on in $s (continuing because of -Force)" }
        else { throw "testsigning is not on in $s. Run: bcdedit /store `"$s`" /set {default} testsigning on  (or use -Force)" }
    }
}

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
        if (Test-Reg $key) { Invoke-Reg delete $key /f }
    } else {
        if (-not (Test-Reg "$services\FltMgr")) { throw 'this Windows has no FltMgr service' }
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
