<#
.SYNOPSIS
  Wi-Fi driver (BCM4356A3, WiFiCx) on the Switch Lite's Windows (Administrator).

  -Mode Install : pnputil /add-driver switchwifi.inf /install, then report
  -Mode Status  : report the device (ACPI\SWOA0D01) and what the driver recorded
  -Mode Remove  : remove the driver package
  -Mode Firmware: copy YOUR OWN brcmfmac4356A3-pcie.bin and brcmfmac4356A3-pcie.txt from this folder (or .\firmware)
                  to System32\drivers\SwitchWOA

  Log: %SystemDrive%\SwitchWOA-Wifi.txt

  The firmware and the board calibration file are NOT part of this kit (they may not be redistributed). Take them from your own
  Switch (Switchroot /lib/firmware/brcm/) or from linux-firmware. Needs a WinX build with WifiPrepare.efi (ACPI\SWOA0D01 present).
#>
param([Parameter(Mandatory = $true)][ValidateSet('Install', 'Status', 'Remove', 'Firmware')][string]$Mode)

$ErrorActionPreference = 'Continue'
# Windows PowerShell on Windows 10 ARM64 is x86: reach System32 via Sysnative.
$Sys = Join-Path $env:windir 'Sysnative'
if (-not (Test-Path (Join-Path $Sys 'pnputil.exe'))) { $Sys = Join-Path $env:windir 'System32' }
$Pnputil = Join-Path $Sys 'pnputil.exe'
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Log = "$env:SystemDrive\SwitchWOA-Wifi.txt"
$Hwid = 'ACPI\SWOA0D01'
$Service = 'switchwifi'
function Log([string]$s) { Write-Host $s; Add-Content -Path $Log -Value $s -Encoding UTF8 }
$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $isAdmin) { Write-Host 'Run this from an elevated (Administrator) prompt.'; exit 1 }
Log ''
Log "=== switchwifi $Mode  $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')"

$FwDir = Join-Path $Sys 'drivers\SwitchWOA'
function Copy-Firmware {
  $n = 0
  foreach ($f in 'brcmfmac4356A3-pcie.bin', 'brcmfmac4356A3-pcie.txt') {
    $src = @((Join-Path $Here $f), (Join-Path $Here "firmware\$f")) | Where-Object { Test-Path $_ } | Select-Object -First 1
    if ($src) {
      New-Item -ItemType Directory -Force $FwDir | Out-Null
      Copy-Item $src (Join-Path $FwDir $f) -Force
      Log ("firmware: copied {0} ({1} bytes)" -f $f, (Get-Item $src).Length); $n++
    }
  }
  if ($n -eq 0) { Log 'firmware: no brcmfmac4356A3-pcie.bin/.txt in this folder (nothing copied)' }
  return $n
}

function Show-Status {
  $dev = @(Get-CimInstance Win32_PnPEntity -ErrorAction SilentlyContinue | Where-Object { $_.PNPDeviceID -like "$Hwid*" })
  if ($dev.Count -eq 0) { Log "device: NOT FOUND ($Hwid). Is the Switch booted with the matching UEFI / WinX build?" }
  foreach ($d in $dev) {
    Log ("device: {0}  name='{1}' status={2} problem={3} service={4}" -f $d.PNPDeviceID, $d.Name, $d.Status, $d.ConfigManagerErrorCode, $d.Service)
  }
  $rep = @(Get-ChildItem 'HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI\SWOA0D01' -ErrorAction SilentlyContinue |
           ForEach-Object { Get-ItemProperty (Join-Path $_.PSPath 'Device Parameters') -ErrorAction SilentlyContinue } | Where-Object { $_.SwitchWifiReport })
  foreach ($r in $rep) { Log ('SwitchWifiReport: ' + $r.SwitchWifiReport) }
  if (-not $rep) { Log 'SwitchWifiReport: (not written: the driver has not started)' }
  foreach ($a in @(Get-NetAdapter -ErrorAction SilentlyContinue | Where-Object { $_.InterfaceDescription -match 'Switch|BCM|Wi-?Fi' })) {
    Log ("adapter: {0} status={1} link={2}" -f $a.Name, $a.Status, $a.LinkSpeed)
  }
  $fw = Join-Path $Sys 'drivers\SwitchWOA'
  foreach ($f in 'brcmfmac4356A3-pcie.bin', 'brcmfmac4356A3-pcie.txt') {
    $p = Join-Path $fw $f
    Log ("firmware file {0}: {1}" -f $f, $(if (Test-Path $p) { "{0} bytes" -f (Get-Item $p).Length } else { 'MISSING' }))
  }
}

switch ($Mode) {
  'Install' {
    $inf = Join-Path $Here 'switchwifi.inf'
    if (-not (Test-Path $inf)) { Log "missing $inf (this kit is made from the CI build output)"; exit 1 }
    Log "pnputil /add-driver $inf /install"
    (& $Pnputil /add-driver $inf /install 2>&1) | ForEach-Object { Log "  $_" }
    Log "  exit=$LASTEXITCODE"
    Start-Sleep -Seconds 5
    Show-Status
  }
  'Status' { Show-Status }
  'Remove' {
    $oem = @()
    $cur = $null
    foreach ($l in (& $Pnputil /enum-drivers 2>&1)) {
      if ($l -match 'Published Name\s*:\s*(oem\d+\.inf)') { $cur = $Matches[1] }
      elseif ($l -match 'Original Name\s*:\s*switchwifi.inf' -and $cur) { $oem += $cur }
    }
    if (-not $oem) { Log 'no installed package named switchwifi.inf' }
    foreach ($o in $oem) { Log "pnputil /delete-driver $o /uninstall /force"; (& $Pnputil /delete-driver $o /uninstall /force 2>&1) | ForEach-Object { Log "  $_" } }
  }
  'Firmware' { Copy-Firmware | Out-Null; Log 'restart the device (or reboot) so the driver reads the files'; Show-Status }
}
Log 'done. Reboot if the device shows a problem code, then run Status again.'
