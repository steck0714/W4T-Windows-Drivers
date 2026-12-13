# SPDX-License-Identifier: GPL-2.0-only
# Collect what the last boot attempt left on the Switch's SD card, for diagnosing a freeze. Run on a PC with the card
# inserted, in an administrator PowerShell:  .\Collect-SwitchSD.ps1 -Windows E:
# The card is only read. Registry and event logs are copied to the PC first and the copies are opened.
# ASCII only: Windows PowerShell 5.1 reads a script without BOM in the ANSI code page.
param([Parameter(Mandatory)][string]$Windows,
      [string]$Out = (Join-Path ([Environment]::GetFolderPath('Desktop')) ('SwitchSD-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))))
$ErrorActionPreference = 'Stop'

$root = $Windows.TrimEnd('\')
if ($root -ieq $env:SystemDrive) { throw "$root is the Windows of this PC. Point -Windows at the SD card." }
if (-not (Test-Path "$root\Windows\System32\config\SYSTEM")) { throw "no Windows on $root" }
New-Item -ItemType Directory $Out -Force | Out-Null
# registry and event log copies live outside the folder that gets zipped, so they cannot end up in it
$work = Join-Path ([IO.Path]::GetTempPath()) ('SwitchSD-copies-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory $work -Force | Out-Null
$summary = Join-Path $Out 'summary.txt'
function Say([string]$s) { Add-Content -LiteralPath $summary -Value $s -Encoding UTF8 }
function Section([string]$s) { Say ''; Say "===== $s =====" }
# one failing part must not lose the others
function Part([string]$name, [scriptblock]$body) { Section $name; try { & $body } catch { Say "FAILED: $_" } }

Say "Collect-SwitchSD of $root on $(Get-Date -Format o). Times below are UTC; the Switch clock may be wrong."

Part 'newest files (the last things the boot wrote)' {
    $dirs = 'System32\config', 'System32\winevt\Logs', 'System32\LogFiles', 'INF', 'Logs', 'Panther', 'Minidump', 'Prefetch', 'Temp'
    $files = @(foreach ($d in $dirs) { Get-ChildItem -LiteralPath "$root\Windows\$d" -Recurse -File -Force -ErrorAction SilentlyContinue })
    $files += @(Get-ChildItem -LiteralPath "$root\Windows" -File -Force -ErrorAction SilentlyContinue)
    $files | Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 60 | ForEach-Object {
        Say ('{0:yyyy-MM-dd HH:mm:ss}  {1,12}  {2}' -f $_.LastWriteTimeUtc, $_.Length, $_.FullName.Substring($root.Length)) }
}

Part 'text logs and dumps' {
    foreach ($f in 'ntbtlog.txt', 'INF\setupapi.dev.log', 'INF\setupapi.offline.log', 'Panther\setuperr.log', 'Panther\UnattendGC\setuperr.log') {
        $p = "$root\Windows\$f"
        if (-not (Test-Path -LiteralPath $p)) { Say "absent : $f"; continue }
        Say "present: $f"
        Get-Content -LiteralPath $p -Tail 1500 | Set-Content -LiteralPath (Join-Path $Out ($f -replace '\\', '_')) -Encoding UTF8
    }
    $dumps = @(Get-ChildItem -LiteralPath "$root\Windows\Minidump" -Filter *.dmp -Force -ErrorAction SilentlyContinue)
    Say "minidumps: $($dumps.Count); MEMORY.DMP: $(Test-Path "$root\Windows\MEMORY.DMP")"
    $dumps | Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 3 | Copy-Item -Destination $Out
}

Part 'BCD stores' {
    foreach ($d in (Get-PSDrive -PSProvider FileSystem)) {
        if ($d.Root.TrimEnd('\') -ieq $env:SystemDrive) { continue }
        foreach ($rel in 'switchroot\winx\windows\EFI\Microsoft\Boot\BCD', 'EFI\Microsoft\Boot\BCD') {
            $p = $d.Root + $rel
            if (-not (Test-Path -LiteralPath $p)) { continue }
            $copy = Join-Path $work ('BCD-' + $d.Name + '-' + ($rel.Length))
            Copy-Item -LiteralPath $p $copy -Force
            Say "--- $p"
            & bcdedit.exe /store $copy /enum all | ForEach-Object { Say $_ }
        }
    }
}

Part 'services that start at boot (Start 0) and system (Start 1), drivers only' {
    foreach ($n in 'SYSTEM', 'SYSTEM.LOG1', 'SYSTEM.LOG2') {
        $p = "$root\Windows\System32\config\$n"
        if (Test-Path -LiteralPath $p) { Copy-Item -LiteralPath $p (Join-Path $work $n) -Force; (Get-Item -LiteralPath (Join-Path $work $n) -Force).Attributes = 'Normal' }
    }
    & reg.exe load HKLM\SwitchSD (Join-Path $work 'SYSTEM') | Out-Null
    if ($LASTEXITCODE) { throw 'reg load failed (administrator PowerShell?)' }
    try {
        $current = [Microsoft.Win32.Registry]::LocalMachine.OpenSubKey('SwitchSD\Select')
        $set = 'ControlSet{0:d3}' -f [int]$current.GetValue('Current'); $current.Close()
        Say "control set: $set"
        $services = [Microsoft.Win32.Registry]::LocalMachine.OpenSubKey("SwitchSD\$set\Services")
        foreach ($name in $services.GetSubKeyNames()) {
            $k = $services.OpenSubKey($name)
            if (-not $k) { continue }
            $type = $k.GetValue('Type'); $start = $k.GetValue('Start')
            $image = [string]$k.GetValue('ImagePath', '', 'DoNotExpandEnvironmentNames'); $k.Close()
            if ($null -eq $type -or $null -eq $start -or ([int]$type -band 3) -eq 0 -or [int]$start -gt 1) { continue }
            if (-not $image) { $image = "system32\drivers\$name.sys" }
            $rel = $image -replace '^\\\?\?\\', '' -replace '^\\SystemRoot\\|^%SystemRoot%\\', ''
            $file = "$root\Windows\$rel"
            if (-not (Test-Path -LiteralPath $file)) { Say "Start=$start  MISSING FILE  $name  $image"; continue }
            $company = (Get-Item -LiteralPath $file -Force).VersionInfo.CompanyName
            if ($company -notmatch 'Microsoft') { Say "Start=$start  third party   $name  $image  [$company]" }
        }
        $services.Close()
    } finally {
        [gc]::Collect(); [gc]::WaitForPendingFinalizers()
        & reg.exe unload HKLM\SwitchSD | Out-Null
    }
}

Part 'last events' {
    foreach ($log in 'System', 'Microsoft-Windows-Kernel-PnP%4Configuration', 'Microsoft-Windows-CodeIntegrity%4Operational') {
        $p = "$root\Windows\System32\winevt\Logs\$log.evtx"
        if (-not (Test-Path -LiteralPath $p)) { Say "absent : $log"; continue }
        $copy = Join-Path $work "$log.evtx"
        Copy-Item -LiteralPath $p $copy -Force
        $events = @(Get-WinEvent -Path $copy -MaxEvents 300 -ErrorAction SilentlyContinue)
        Say "present: $log ($($events.Count) newest events in $log.txt)"
        $events | ForEach-Object {
            '{0:yyyy-MM-dd HH:mm:ss} id={1} level={2} {3} | {4}' -f $_.TimeCreated.ToUniversalTime(), $_.Id, $_.Level, $_.ProviderName,
                (($_.Properties | ForEach-Object { if ($_.Value -is [byte[]]) { '<bytes>' } else { "$($_.Value)" } }) -join '; ')
        } | Set-Content -LiteralPath (Join-Path $Out "$log.txt") -Encoding UTF8
    }
}

# best effort: the event log reader can keep a copy open until this PowerShell exits
[gc]::Collect(); [gc]::WaitForPendingFinalizers()
Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
Compress-Archive -Path "$Out\*" -DestinationPath "$Out.zip" -Force
"done. Send this file: $Out.zip"
