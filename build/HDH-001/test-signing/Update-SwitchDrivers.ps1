<#
.SYNOPSIS
  Update the SwitchWOA drivers on the Switch's Windows from a new build (run as Administrator, Windows PowerShell 5.1).

  1. Trusts the .cer of THIS build when it is not trusted yet (Root + TrustedPublisher), and the .cer files this build's own CI
     put next to its other kits (drivers\*\*.cer, e.g. the TegraGpu kit, which is signed in a separate CI job). A build made with
     the repository's stable certificate (secrets SWOA_PFX_BASE64 / SWOA_PFX_PASSWORD) has the same .cer every time, so this is a
     no-op; a build with a per-run certificate is trusted automatically here, so updating never needs a manual certificate step.
     Every certificate that is added is logged with its thumbprint.
  2. Installs every driver package (INF) of the build with pnputil, the GPIO/I2C parents first and the display/GPU packages last.
     Windows replaces an installed driver only when the new DriverVer is higher; CI stamps a growing DriverVer into every build
     (tools/ci/stamp_driver_ver.py).
  3. Lists the SWOA* / NVDA* ACPI devices Windows sees (name, status code, service), so a missing node (for example no GPU node)
     or a code 52 (signature not trusted) is visible without opening Device Manager.
  4. Writes what it did to C:\ProgramData\W4T\logs\update-drivers.log. Reboot afterwards when it says so.

  -KitDir   folder that holds the build (the driver folders with INF/SYS/CAT); default: the folder above this script
  -Cer      the build's SwitchWOA-Test.cer; default: found next to this script or in -KitDir
  -CheckOnly   list what would be installed (installed vs new DriverVer), change nothing
  -TrustHayato41200   also trust the .cer of hayato41200's release and install the packages under hayato41200\drivers\
                      (prebuilt SwitchDisplay / SwitchGpu). Off by default: the trusted set stays "this repository's CI only".
                      A package that the build itself also contains is never taken from hayato41200\drivers\.
  -IncludeWifiProbe   also install switchwprobe.inf. By default it is skipped when switchwlan.inf is present, because both
                      claim ACPI\SWOA0D01.
  Test signing must already be on (Install-TestSigning.cmd once). Firmware is NOT part of a driver update: fwfetch keeps it.
#>
param(
  [string]$KitDir = (Split-Path -Parent $PSScriptRoot),
  [string]$Cer = '',
  [switch]$CheckOnly,
  [switch]$TrustHayato41200,
  [switch]$IncludeWifiProbe
)
$ErrorActionPreference = 'Continue'
$Sys = Join-Path $env:windir 'Sysnative'      # 32-bit PowerShell on ARM64: reach the real System32
if (-not (Test-Path (Join-Path $Sys 'pnputil.exe'))) { $Sys = Join-Path $env:windir 'System32' }
$Pnp = Join-Path $Sys 'pnputil.exe'
$logDir = Join-Path $env:ProgramData 'W4T\logs'; New-Item -ItemType Directory -Force $logDir | Out-Null
$Log = Join-Path $logDir 'update-drivers.log'
function Log([string]$s) { Write-Host $s; Add-Content -Path $Log -Value ("{0:u} {1}" -f (Get-Date), $s) -Encoding UTF8 }
if (-not ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) { Write-Host 'Run this from an elevated (Administrator) PowerShell.'; exit 1 }

function IsHayato([string]$path) { return ($path -match '\\hayato41200\\') }

if (-not $Cer) {
  $Cer = @((Join-Path $PSScriptRoot 'SwitchWOA-Test.cer'), (Join-Path $KitDir 'SwitchWOA-Test.cer'), (Join-Path $KitDir 'test-signing\SwitchWOA-Test.cer')) | Where-Object { Test-Path $_ } | Select-Object -First 1
}
if (-not $CheckOnly) {
  if (-not $Cer -or -not (Test-Path $Cer)) { Log 'no SwitchWOA-Test.cer found: put it next to this script or pass -Cer (needed to trust the signature)'; exit 1 }
  # the build's own .cer first, then the .cer files of this build's other kits (drivers\<kit>\...), then (opt-in) hayato41200's
  $certFiles = @($Cer)
  $certFiles += @(Get-ChildItem (Join-Path $KitDir 'drivers') -Recurse -Filter *.cer -ErrorAction SilentlyContinue | ForEach-Object { $_.FullName })
  if ($TrustHayato41200) {
    $certFiles += @(Get-ChildItem (Join-Path $KitDir 'hayato41200\drivers') -Recurse -Filter *.cer -ErrorAction SilentlyContinue | ForEach-Object { $_.FullName })
  }
  $seen = @{}
  foreach ($cf in $certFiles) {
    $c = New-Object Security.Cryptography.X509Certificates.X509Certificate2 $cf
    if ($seen.ContainsKey($c.Thumbprint)) { continue }
    $seen[$c.Thumbprint] = $true
    foreach ($store in 'Root', 'TrustedPublisher') {
      $s = New-Object Security.Cryptography.X509Certificates.X509Store $store, 'LocalMachine'
      $s.Open('ReadWrite')
      if ($s.Certificates | Where-Object { $_.Thumbprint -eq $c.Thumbprint }) { Log "certificate $($c.Thumbprint) already trusted in $store ($cf)" }
      else { $s.Add($c); Log "certificate $($c.Thumbprint) ($($c.Subject), until $($c.NotAfter.ToString('yyyy-MM-dd'))) added to $store (from $cf)" }
      $s.Close()
    }
  }
  if ((& (Join-Path $Sys 'bcdedit.exe') /enum '{current}' 2>$null | Out-String) -notmatch 'testsigning\s+Yes') { Log 'WARNING: test signing is off. Run Install-TestSigning.cmd once and reboot, or the new drivers will not load.' }
}

$all = @(Get-ChildItem $KitDir -Recurse -Filter *.inf -ErrorAction SilentlyContinue | Where-Object { $_.FullName -notmatch '\\(test-signing|fwfetch)\\' })
if (-not $all) { Log "no INF files under $KitDir"; exit 1 }

# names the build itself provides: a hayato41200 copy of the same INF is never used next to it
$ownNames = @{}
foreach ($f in $all) { if (-not (IsHayato $f.FullName)) { $ownNames[$f.Name.ToLower()] = $true } }
$infs = @()
foreach ($f in $all) {
  $n = $f.Name.ToLower()
  if (IsHayato $f.FullName) {
    if ($ownNames.ContainsKey($n)) { Log "SKIP $($f.Name) (hayato41200 copy; this build has its own $($f.Name))"; continue }
    if (-not $TrustHayato41200) { Log "SKIP $($f.Name) (hayato41200 package; pass -TrustHayato41200 to trust its certificate and install it)"; continue }
  }
  if ($n -eq 'switchwprobe.inf' -and -not $IncludeWifiProbe -and $ownNames.ContainsKey('switchwlan.inf')) { Log "SKIP $($f.Name) (same ACPI\SWOA0D01 as switchwlan.inf; pass -IncludeWifiProbe to install it anyway)"; continue }
  $infs += $f
}

# GPIO / I2C parents first, display and GPU packages last; everything else in between
function Rank([string]$name) {
  switch ($name.ToLower()) {
    'tegra210gpio.inf' { return 0 }
    'tegra210i2c.inf' { return 1 }
    'nvtsdhc.inf' { return 2 }
    'switchdisplay.inf' { return 20 }
    'switchgpu.inf' { return 21 }
    'tegragpuprobe.inf' { return 22 }
    'tegragpurender.inf' { return 23 }
    default { return 10 }
  }
}
$infs = @($infs | Sort-Object @{ Expression = { Rank $_.Name } }, @{ Expression = { $_.Name } })

$fail = 0; $changed = 0
foreach ($f in $infs) {
  $ver = (Select-String -Path $f.FullName -Pattern '^\s*DriverVer\s*=\s*(.+)$' -List | ForEach-Object { $_.Matches[0].Groups[1].Value.Trim() })
  if ($CheckOnly) { Log "would install $($f.Name) DriverVer $ver"; continue }
  $out = & $Pnp /add-driver $f.FullName /install 2>&1 | Out-String
  $code = $LASTEXITCODE
  # 0 = installed / updated, 3010 = ok but reboot, 259 (NO_MORE_ITEMS) = nothing newer to install
  if ($code -eq 0 -or $code -eq 3010) {
    $changed++
    $msg = "OK   $($f.Name) $ver"
    if ($code -eq 3010) { $msg = "$msg (reboot needed)" }
    Log $msg
  }
  elseif ($out -match 'already|up to date|newer') { Log "SAME $($f.Name) $ver (the installed driver is already this version or newer)" }
  else { $fail++; Log "FAIL $($f.Name) $ver exit=$code : $($out.Trim() -replace '\s+', ' ')" }
}
if (-not $CheckOnly) { Log "done: $changed installed/updated, $fail failed. Reboot to load updated drivers." }

# What does Windows see? ConfigManagerErrorCode: 0 = working, 28 = no driver, 52 = signature not trusted, 10 = could not start
try {
  $devs = @(Get-CimInstance Win32_PnPEntity -ErrorAction Stop | Where-Object { $_.PNPDeviceID -like 'ACPI\SWOA*' -or $_.PNPDeviceID -like 'ACPI\NVDA*' })
  Log "ACPI devices of the Switch seen by Windows: $($devs.Count)"
  foreach ($d in ($devs | Sort-Object PNPDeviceID)) { Log ("  {0}  code={1}  service={2}  {3}" -f $d.PNPDeviceID, $d.ConfigManagerErrorCode, $d.Service, $d.Name) }
  $ids = @($devs | ForEach-Object { $_.PNPDeviceID })
  if (@($ids | Where-Object { $_ -like 'ACPI\SWOA0F01*' }).Count) { Log 'GPU node: ACPI\SWOA0F01 present (served by switchgpu)' }
  elseif (@($ids | Where-Object { $_ -like 'ACPI\SWOA0F02*' }).Count) { Log 'GPU node: ACPI\SWOA0F02 present (served by tegragpuprobe / tegragpurender)' }
  else { Log 'GPU node: neither ACPI\SWOA0F01 nor ACPI\SWOA0F02 is visible - the UEFI/DSDT in use does not expose a GPU device, so no GPU driver can bind' }
  if (-not @($ids | Where-Object { $_ -like 'ACPI\SWOA0E01*' }).Count) { Log 'Display node: ACPI\SWOA0E01 is not visible - switchdisplay needs a UEFI (winx R408+) whose DSDT has the DISP node' }
} catch { Log "could not list the ACPI devices: $($_.Exception.Message)" }
exit $(if ($fail) { 1 } else { 0 })
