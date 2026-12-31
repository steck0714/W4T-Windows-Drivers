<#
.SYNOPSIS
  Collect the driver logs and device states into one zip (Administrator). Nothing on the system is changed.
  -OutDir: where the zip goes (default: the desktop).
#>
param([string]$OutDir = [Environment]::GetFolderPath('Desktop'))

$ErrorActionPreference = 'Continue'
$name = 'SwitchLogs-' + (Get-Date -Format 'yyyyMMdd-HHmmss')
$work = Join-Path ([IO.Path]::GetTempPath()) $name
New-Item -ItemType Directory -Force -Path $work | Out-Null

function Save([string]$file, [scriptblock]$what) {
  try { & $what 2>&1 | Out-String -Width 300 | Set-Content -Path (Join-Path $work $file) -Encoding UTF8 }
  catch { "failed: $_" | Set-Content -Path (Join-Path $work $file) -Encoding UTF8 }
}

Save 'os.txt' {
  Get-CimInstance Win32_OperatingSystem | Select-Object Caption, Version, BuildNumber, LastBootUpTime | Format-List
  Get-CimInstance Win32_BIOS | Select-Object SMBIOSBIOSVersion, ReleaseDate | Format-List
}
Save 'devices.txt' {
  Get-CimInstance Win32_PnPEntity |
    Where-Object { $_.PNPDeviceID -like 'ACPI\SWOA*' -or $_.PNPDeviceID -like 'ACPI\NVDA*' -or $_.ConfigManagerErrorCode -ne 0 } |
    Sort-Object PNPDeviceID | Format-Table ConfigManagerErrorCode, PNPDeviceID, Service, Name -AutoSize
}
Save 'tegragpu.txt' { 'AllowNativeBoot present: ' + (Test-Path 'HKLM:\SYSTEM\CurrentControlSet\Services\tegragpurender\AllowNativeBoot') }
Save 'battery.txt' { Get-CimInstance Win32_Battery | Format-List * }

# the drivers' Parameters keys, numbers and strings only (binary values can hold Bluetooth keys)
Save 'driver-parameters.txt' {
  Get-ChildItem 'HKLM:\SYSTEM\CurrentControlSet\Services' |
    Where-Object { $_.PSChildName -like 'switch*' -or $_.PSChildName -like 'tegra*' } |
    ForEach-Object {
      $key = Join-Path $_.PSPath 'Parameters'
      if (Test-Path $key) {
        "[$($_.PSChildName)]"
        $item = Get-Item $key
        foreach ($v in $item.GetValueNames()) {
          if ($item.GetValueKind($v) -ne 'Binary') { '{0} = {1}' -f $v, $item.GetValue($v) }
        }
        ''
      }
    }
}
Save 'pnputil-drivers.txt' { pnputil.exe /enum-drivers }

$logs = @()
$logs += Get-ChildItem -Path "$env:SystemDrive\SwitchWOA-*.txt" -ErrorAction SilentlyContinue
$logs += Get-ChildItem -Path "$env:ProgramData\W4T\logs\*.log" -ErrorAction SilentlyContinue
foreach ($d in Get-PSDrive -PSProvider FileSystem) {
  $logs += Get-ChildItem -Path (Join-Path $d.Root 'winx-boot.log') -ErrorAction SilentlyContinue
}
foreach ($f in $logs) { Copy-Item -LiteralPath $f.FullName -Destination $work -ErrorAction SilentlyContinue }

$zip = Join-Path $OutDir ($name + '.zip')
Compress-Archive -Path (Join-Path $work '*') -DestinationPath $zip -Force
if (Test-Path $zip) { Remove-Item -Recurse -Force $work; Write-Host "Saved: $zip" }
else { Write-Host "Could not make the zip. The files are in $work" }
