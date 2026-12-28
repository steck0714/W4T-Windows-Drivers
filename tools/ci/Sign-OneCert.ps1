<#
.SYNOPSIS
  Re-signs EVERY driver binary and catalog under build/ with ONE test certificate, so one .cer covers
  the whole set (drivers, TegraGpu, hayato41200 copies). Each CI job signs with its own certificate
  otherwise, and a failing driver cannot be told apart from an untrusted one.
  Re-signing a .sys/.dll does not change its Authenticode hash, so the existing .cat stays valid;
  the .cat is re-signed too. Refreshes every SwitchWOA-Test*.cer, SHA256SUMS*.txt and MANIFEST.json.
  Secrets SWOA_PFX_BASE64 / SWOA_PFX_PASSWORD give the same certificate on every run.
#>
param([string]$Root = 'build')
$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path $Root).Path

if ($env:PFX_B64) {
    $f = Join-Path $env:RUNNER_TEMP 'one.pfx'
    [IO.File]::WriteAllBytes($f, [Convert]::FromBase64String($env:PFX_B64))
    $cert = Import-PfxCertificate -FilePath $f -CertStoreLocation Cert:\CurrentUser\My -Password (ConvertTo-SecureString $env:PFX_PASS -AsPlainText -Force)
    Remove-Item $f -Force
} else {
    $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject 'CN=SwitchWOA Test Driver Signing' `
        -CertStoreLocation Cert:\CurrentUser\My -KeyAlgorithm RSA -KeyLength 2048 -HashAlgorithm SHA256 -NotAfter (Get-Date).AddYears(5)
}
$signtool = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\10.*\x64\signtool.exe" | Sort-Object FullName -Descending | Select-Object -First 1
if (-not $signtool) { throw 'signtool.exe not found' }

# .sys and .cat everywhere; .dll only next to an .inf (user-mode driver parts), never Microsoft-signed ones. apps/ is not touched.
$files = @(Get-ChildItem $Root -Recurse -File | Where-Object {
    $_.FullName -notmatch '[\\/]apps[\\/]' -and (
        $_.Extension -in '.sys', '.cat' -or
        ($_.Extension -eq '.dll' -and (Get-ChildItem $_.DirectoryName -Filter *.inf) -and
         "$((Get-AuthenticodeSignature $_.FullName).SignerCertificate.Subject)" -notmatch 'Microsoft'))
} | Sort-Object { $_.Extension -eq '.cat' }, FullName)
if ($files.Count -eq 0) { throw "nothing to sign under $Root" }
foreach ($f in $files) {
    & $signtool.FullName sign /q /fd sha256 /sha1 $cert.Thumbprint /s My $f.FullName
    if ($LASTEXITCODE) { throw "signtool failed: $($f.FullName)" }
}
$wrong = @($files | Where-Object { (Get-AuthenticodeSignature $_.FullName).SignerCertificate.Thumbprint -ne $cert.Thumbprint })
if ($wrong.Count) { throw "not signed by the one certificate: $($wrong.FullName -join ', ')" }

$der = $cert.Export([Security.Cryptography.X509Certificates.X509ContentType]::Cert)
Get-ChildItem $Root -Recurse -File -Filter 'SwitchWOA-Test*.cer' | ForEach-Object { [IO.File]::WriteAllBytes($_.FullName, $der) }

function Hash($p) { (Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash.ToLower() }
function Save($path, $text) { [IO.File]::WriteAllText($path, $text, (New-Object Text.UTF8Encoding $false)) }
foreach ($m in Get-ChildItem $Root -Recurse -File -Filter MANIFEST.json) {
    $j = Get-Content $m.FullName -Raw | ConvertFrom-Json
    $j.files = @($j.files | Where-Object { Test-Path -LiteralPath (Join-Path $m.DirectoryName $_.path) })   # drop removed drivers
    foreach ($e in $j.files) {
        $p = Join-Path $m.DirectoryName $e.path
        $e.sha256 = Hash $p; $e.size = (Get-Item -LiteralPath $p).Length
    }
    Save $m.FullName (((ConvertTo-Json $j -Depth 8) -replace "`r`n", "`n") + "`n")
}
foreach ($s in Get-ChildItem $Root -Recurse -File -Filter 'SHA256SUMS*.txt') {
    # paths are relative to the list's folder (SHA256SUMS-agent.txt: to the drivers folder above it)
    $base = if ($s.Name -eq 'SHA256SUMS-agent.txt') { Split-Path $s.DirectoryName } else { $s.DirectoryName }
    $lines = foreach ($line in Get-Content -LiteralPath $s.FullName) {
        if ($line -match '^[0-9a-fA-F]{64}( [ *])(.+)$') {
            $sep = $Matches[1]; $rel = $Matches[2]; $p = Join-Path $base $rel
            if (Test-Path -LiteralPath $p) { "$(Hash $p)$sep$rel" }     # a removed file leaves the list
        } else { $line }
    }
    Save $s.FullName (($lines -join "`n") + "`n")
}
$info = "All driver binaries and catalogs under build/ are signed with ONE certificate.`nsubject:    $($cert.Subject)`nthumbprint: $($cert.Thumbprint)`n" +
        $(if ($env:PFX_B64) { "source:     repository secret (same on every run)`n" } else { "source:     new self-signed certificate of this run (install the .cer again after each build)`n" })
Save (Join-Path $Root 'SIGNING.txt') $info
Write-Host "$($files.Count) file(s) signed with $($cert.Thumbprint)"
