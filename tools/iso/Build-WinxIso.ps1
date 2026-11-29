<#
.SYNOPSIS
  ドライバと証明書を入れた ARM64 Windows の ISO を作る。
  Build an ARM64 Windows ISO with the Switch drivers and the test certificate already inside.
  Run on a Windows PC with the ADK (Deployment Tools), in an elevated PowerShell.

.DESCRIPTION
  Input: an ARM64 Windows ISO that YOU supply (Windows 10 ARM64, or Windows 11 22000 / 22621 / 22631).
  Windows 11 24H2 and newer (26100+) do not boot on the Cortex-A57 (ARMv8.0) of the Switch: the script stops on them.

  1. mount the source ISO and copy it to <WorkDir>\iso
  2. install.esd is converted; install.wim is cut down to the ONE edition you pick (-Index), which keeps it small
  3. install.wim (that edition): dism /Add-Driver for every -Drivers folder, then the public .cer (-Cer) is put into the
     offline Trusted Root and Trusted Publishers stores (same method as add-cert-offline.ps1)
  4. boot.wim index 1 (WinPE) and 2 (Setup): the same drivers and certificate (skip with -SkipBootWim)
  5. oscdimg writes a UEFI-bootable ISO (-OutIso)

  Every mount is discarded if anything fails. Nothing here touches a Switch or an SD card.

  The Switch does not boot an ISO by itself. Use the result like this: take sources\install.wim from the ISO (or from
  <WorkDir>\iso\sources) and give it to the WinX WinPE installer (IMAGE= in winx-install.ini, or put it in winx-install\).
  The drivers are then already in the image. The ISO is also fine for a VM or another ARM64 PC.

  NOT run here: there was no Windows, DISM or oscdimg where this was written. Unverified. Check the log lines it prints.

.PARAMETER SourceIso   ARM64 Windows ISO.
.PARAMETER OutIso      ISO to write. Must not exist.
.PARAMETER Drivers     One or more folders with .inf drivers (searched recursively).
.PARAMETER Cer         Public test certificate (.cer) for the drivers. Never a .pfx.
.PARAMETER Index       Edition number in install.wim / install.esd. Omit it to list them.
.PARAMETER WorkDir     Scratch folder (needs about 3 times the ISO size free). Default: C:\WinxIso.
.PARAMETER ForceUnsigned  dism /ForceUnsigned for the drivers (test builds).
.PARAMETER SkipBootWim    Leave boot.wim alone.
.PARAMETER AdkRoot     Windows Kits ADK folder.

.EXAMPLE
  .\Build-WinxIso.ps1 -SourceIso D:\Win11_22621_arm64.iso -Index 1 -OutIso D:\winx-22621.iso `
      -Drivers D:\Stage6Kit\nvtsdhc, D:\drivers -Cer D:\SwitchWOA-Test.cer -ForceUnsigned
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$SourceIso,
    [Parameter(Mandatory = $true)][string]$OutIso,
    [string[]]$Drivers = @(),
    [string]$Cer,
    [int]$Index = 0,
    [string]$WorkDir = 'C:\WinxIso',
    [switch]$ForceUnsigned,
    [switch]$SkipBootWim,
    [string]$AdkRoot = "${env:ProgramFiles(x86)}\Windows Kits\10\Assessment and Deployment Kit"
)

$ErrorActionPreference = 'Stop'

function Assert-Native([string]$what) {
    if ($LASTEXITCODE -ne 0) { throw "$what failed (exit code $LASTEXITCODE)." }
}

$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $isAdmin) { throw 'Run this from an elevated (Administrator) PowerShell.' }
if (-not (Test-Path $SourceIso)) { throw "Source ISO not found: $SourceIso" }
if (Test-Path $OutIso) { throw "$OutIso already exists. Not overwritten." }
if ($Cer -and $Cer -match '\.pfx$') { throw 'Give the PUBLIC .cer, never a .pfx (it holds the private key).' }
if ($Cer -and -not (Test-Path $Cer)) { throw "Certificate not found: $Cer" }
foreach ($d in $Drivers) { if (-not (Test-Path $d)) { throw "Driver folder not found: $d" } }

$deploy  = Join-Path $AdkRoot 'Deployment Tools'
$dandi   = Join-Path $deploy 'DandISetEnv.bat'
# oscdimg must run on THIS PC: take the folder that matches the host CPU.
$hostDir = if ($env:PROCESSOR_ARCHITECTURE -eq 'ARM64') { 'arm64' } else { 'amd64' }
$oscdimg = Join-Path $deploy "$hostDir\Oscdimg\oscdimg.exe"
if (-not (Test-Path $oscdimg)) { $oscdimg = Join-Path $deploy 'amd64\Oscdimg\oscdimg.exe' }
if (-not (Test-Path $oscdimg)) { throw "oscdimg.exe not found under $deploy. Install the ADK Deployment Tools, or pass -AdkRoot." }

if (Test-Path $WorkDir) { throw "$WorkDir already exists. Delete it or pass another -WorkDir." }
$iso   = Join-Path $WorkDir 'iso'
$mount = Join-Path $WorkDir 'mount'
New-Item -ItemType Directory -Force $iso, $mount | Out-Null

# ---- certificate helper: same method as drivers/t210-icosa/add-cert-offline.ps1
function Add-OfflineCert([string]$MountDir, [string]$CerPath) {
    $hive = 'WINXISO'
    $cert = New-Object System.Security.Cryptography.X509Certificates.X509Certificate2 ((Resolve-Path $CerPath).Path)
    $thumb = $cert.Thumbprint
    & reg.exe load "HKLM\$hive" "$MountDir\Windows\System32\config\SOFTWARE" | Out-Null
    Assert-Native 'reg load SOFTWARE'
    try {
        $tmp = 'WinxIsoTemp'
        $store = New-Object System.Security.Cryptography.X509Certificates.X509Store ($tmp, 'CurrentUser')
        $store.Open('ReadWrite'); $store.Add($cert); $store.Close()
        try {
            $blob = (Get-ItemProperty -Path "HKCU:\Software\Microsoft\SystemCertificates\$tmp\Certificates\$thumb" -Name Blob).Blob
            if (-not $blob) { throw 'certificate blob not found' }
            foreach ($name in 'ROOT', 'TrustedPublisher') {
                $key = "HKLM:\$hive\Microsoft\SystemCertificates\$name\Certificates\$thumb"
                New-Item -Path $key -Force | Out-Null
                New-ItemProperty -Path $key -Name Blob -PropertyType Binary -Value $blob -Force | Out-Null
            }
            Write-Host "   certificate $thumb added to ROOT and TrustedPublisher"
        }
        finally {
            Remove-Item -Path "HKCU:\Software\Microsoft\SystemCertificates\$tmp" -Recurse -Force -ErrorAction SilentlyContinue
        }
    }
    finally {
        [GC]::Collect(); [GC]::WaitForPendingFinalizers()
        & reg.exe unload "HKLM\$hive" | Out-Null
    }
}

# ---- service one mounted image: drivers + certificate
function Update-Image([string]$Wim, [int]$Idx, [string]$Label) {
    Write-Host "== $Label  ($Wim, index $Idx)"
    $mounted = $false
    try {
        & dism.exe /Mount-Image /ImageFile:"$Wim" /Index:$Idx /MountDir:"$mount"
        Assert-Native 'dism /Mount-Image'
        $mounted = $true
        foreach ($d in $Drivers) {
            Write-Host "   add driver $d"
            $a = @("/Image:$mount", '/Add-Driver', "/Driver:$d", '/Recurse')
            if ($ForceUnsigned) { $a += '/ForceUnsigned' }
            & dism.exe @a
            Assert-Native "dism /Add-Driver $d"
        }
        if ($Drivers.Count) {
            $n = @(& dism.exe /Image:"$mount" /Get-Drivers | Select-String 'Published Name').Count
            Write-Host "   third-party drivers in this image now: $n"
        }
        if ($Cer) { Add-OfflineCert $mount $Cer }
        & dism.exe /Unmount-Image /MountDir:"$mount" /Commit
        Assert-Native 'dism /Unmount-Image /Commit'
        $mounted = $false
    }
    finally {
        if ($mounted) {
            Write-Warning "discarding the mount of $Wim"
            & dism.exe /Unmount-Image /MountDir:"$mount" /Discard
        }
    }
}

# ---- 1. copy the ISO
Write-Host "== copy $SourceIso"
$img = Mount-DiskImage -ImagePath (Resolve-Path $SourceIso).Path -PassThru
try {
    $letter = ($img | Get-Volume).DriveLetter
    if (-not $letter) { throw 'The mounted ISO has no drive letter.' }
    & robocopy.exe "${letter}:\" $iso /E /NFL /NDL /NJH /NJS /NP | Out-Null
    if ($LASTEXITCODE -ge 8) { throw "robocopy failed (exit code $LASTEXITCODE)." }
    $global:LASTEXITCODE = 0
}
finally {
    Dismount-DiskImage -ImagePath (Resolve-Path $SourceIso).Path | Out-Null
}
Get-ChildItem $iso -Recurse -Force | ForEach-Object { if ($_.Attributes -band 'ReadOnly') { $_.Attributes = $_.Attributes -bxor 'ReadOnly' } }

$src = Join-Path $iso 'sources'
$wim = Join-Path $src 'install.wim'
$esd = Join-Path $src 'install.esd'
$srcImage = if (Test-Path $wim) { $wim } elseif (Test-Path $esd) { $esd } else { throw 'sources\install.wim / install.esd not found in the ISO.' }

# ---- 2. pick the edition, check architecture and build
$info = & dism.exe /Get-WimInfo /WimFile:"$srcImage" | Out-String
if ($Index -le 0) {
    Write-Host $info
    throw 'Pass -Index <number> with the edition you want (see the list above).'
}
$one = & dism.exe /Get-WimInfo /WimFile:"$srcImage" /Index:$Index | Out-String
Assert-Native 'dism /Get-WimInfo'
if ($one -notmatch '(?im)^\s*Architecture\s*:\s*(arm64|ARM64)') { throw "Index $Index is not ARM64:`n$one" }
if ($one -match '(?im)^\s*Version\s*:\s*\d+\.\d+\.(\d+)') {
    $build = [int]$Matches[1]
    if ($build -ge 26100) { throw "Build $build (24H2 or newer) does not boot on the Switch's Cortex-A57. Use 22000 / 22621 / 22631." }
    Write-Host "   build $build, ARM64, index $Index"
}
else { Write-Warning 'Could not read the build number. Check it is 22000 / 22621 / 22631 or Windows 10.' }

$newWim = Join-Path $src 'install-one.wim'
Write-Host '== export the chosen edition to a new install.wim'
& dism.exe /Export-Image /SourceImageFile:"$srcImage" /SourceIndex:$Index /DestinationImageFile:"$newWim" /Compress:max /CheckIntegrity
Assert-Native 'dism /Export-Image'
Remove-Item $srcImage -Force
Move-Item $newWim $wim -Force

# ---- 3. install.wim, 4. boot.wim
Update-Image $wim 1 'install.wim'
if (-not $SkipBootWim) {
    $boot = Join-Path $src 'boot.wim'
    if (-not (Test-Path $boot)) { throw 'sources\boot.wim not found.' }
    Update-Image $boot 1 'boot.wim (WinPE)'
    Update-Image $boot 2 'boot.wim (Setup)'
}

# ---- 5. ISO
$efisys = Join-Path $iso 'efi\microsoft\boot\efisys.bin'
if (-not (Test-Path $efisys)) { $efisys = Join-Path $iso 'efi\microsoft\boot\efisys_noprompt.bin' }
if (-not (Test-Path $efisys)) { throw 'efisys.bin not found in the ISO (efi\microsoft\boot).' }
Write-Host "== oscdimg -> $OutIso"
& $oscdimg -m -o -u2 -udfver102 -lWINX_ARM64 "-bootdata:1#pEF,e,b$efisys" $iso $OutIso
Assert-Native 'oscdimg'

Write-Host ''
Write-Host "Done: $OutIso"
Write-Host "install.wim for the WinX installer: $wim   (copy it before you delete $WorkDir)"
