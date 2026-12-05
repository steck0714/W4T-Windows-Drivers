<#
.SYNOPSIS
  USB-C host mailbox driver (tegraxusb, Falcon mailbox + LFPS) on the Switch Lite's Windows (Administrator).

  -Mode Install : pnputil /add-driver tegraxusb.inf /install, then report
  -Mode Status  : report the device (ACPI\SWOA0D02) and what the driver recorded
  -Mode Remove  : remove the driver package

  Log: %SystemDrive%\SwitchWOA-Xusb.txt

  Needs a WinX build with -D SWITCH_LITE_XUSB=1 (UsbPrepare.efi), the matching Switchroot B01 Falcon firmware staged by that
  installer, and switchbattery 1.0.0.7 or newer for port power. If UsbPrepare fails, Windows boots with the xHCI and mailbox
  devices hidden and this driver will not appear.
#>
param([Parameter(Mandatory = $true)][ValidateSet('Install', 'Status', 'Remove')][string]$Mode)

$ErrorActionPreference = 'Continue'
# Windows PowerShell on Windows 10 ARM64 is x86: reach System32 via Sysnative.
$Sys = Join-Path $env:windir 'Sysnative'
if (-not (Test-Path (Join-Path $Sys 'pnputil.exe'))) { $Sys = Join-Path $env:windir 'System32' }
$Pnputil = Join-Path $Sys 'pnputil.exe'
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Log = "$env:SystemDrive\SwitchWOA-Xusb.txt"
$Hwid = 'ACPI\SWOA0D02'
$Service = 'tegraxusb'
function Log([string]$s) { Write-Host $s; Add-Content -Path $Log -Value $s -Encoding UTF8 }
$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $isAdmin) { Write-Host 'Run this from an elevated (Administrator) prompt.'; exit 1 }
Log ''
Log "=== tegraxusb $Mode  $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')"

function Show-Status {
  $dev = @(Get-CimInstance Win32_PnPEntity -ErrorAction SilentlyContinue | Where-Object { $_.PNPDeviceID -like "$Hwid*" })
  if ($dev.Count -eq 0) { Log "device: NOT FOUND ($Hwid). Is the Switch booted with the matching UEFI / WinX build?" }
  foreach ($d in $dev) {
    Log ("device: {0}  name='{1}' status={2} problem={3} service={4}" -f $d.PNPDeviceID, $d.Name, $d.Status, $d.ConfigManagerErrorCode, $d.Service)
  }
  $p = Get-ItemProperty "HKLM:\SYSTEM\CurrentControlSet\Services\$Service\Parameters" -ErrorAction SilentlyContinue
  if ($p) {
    $vals = $p.PSObject.Properties | Where-Object { $_.Name -notmatch '^PS' } | ForEach-Object { if ($_.Value -is [int] -or $_.Value -is [uint32]) { '{0}=0x{1:X}' -f $_.Name, [uint32]$_.Value } else { '{0}={1}' -f $_.Name, $_.Value } }
    Log ('driver trace: ' + ($vals -join ' '))
  } else { Log 'driver trace: (no Parameters key: the driver has not run)' }
  foreach ($h in @(Get-CimInstance Win32_USBController -ErrorAction SilentlyContinue)) {
    Log ("usb controller: '{0}' status={1} problem={2}" -f $h.Name, $h.Status, $h.ConfigManagerErrorCode)
  }
  foreach ($h in @(Get-CimInstance Win32_USBHub -ErrorAction SilentlyContinue)) {
    Log ("usb hub/device: '{0}' status={1}" -f $h.Name, $h.Status)
  }
}

switch ($Mode) {
  'Install' {
    $inf = Join-Path $Here 'tegraxusb.inf'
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
      elseif ($l -match 'Original Name\s*:\s*tegraxusb.inf' -and $cur) { $oem += $cur }
    }
    if (-not $oem) { Log 'no installed package named tegraxusb.inf' }
    foreach ($o in $oem) { Log "pnputil /delete-driver $o /uninstall /force"; (& $Pnputil /delete-driver $o /uninstall /force 2>&1) | ForEach-Object { Log "  $_" } }
  }

}
Log 'done. Reboot if the device shows a problem code, then run Status again.'
