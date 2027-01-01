<#
.SYNOPSIS
  SD の Windows を ESP 手法 / アクティブマーク手法のどちらで起動するかを切り替える (別の PC で管理者として実行)。
.DESCRIPTION
  選んだ起動パーティションに bcdboot で EFI と BCD を作り、testsigning を付け、そのパーティションだけを active にする。
  -Apply を付けないと確認と予定の表示だけで、何も書かない。実機と実際の SD では未確認。
.EXAMPLE
  .\Set-SwitchBootMode.ps1 -Mode Active -BootLetter D -WindowsLetter E
  .\Set-SwitchBootMode.ps1 -Mode Esp -BootLetter F -WindowsLetter E -Apply
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('Esp', 'Active')][string]$Mode,
    [Parameter(Mandatory)][ValidatePattern('^[A-Za-z]$')][string]$BootLetter,
    [Parameter(Mandatory)][ValidatePattern('^[A-Za-z]$')][string]$WindowsLetter,
    [switch]$Apply
)
$ErrorActionPreference = 'Stop'

$boot = '{0}:' -f $BootLetter.ToUpper()
$win = '{0}:' -f $WindowsLetter.ToUpper()
if ($boot -eq $win) { throw '起動パーティションと Windows は別のドライブを指定してください。' }
if ($win -eq $env:SystemDrive -or $boot -eq $env:SystemDrive) { throw 'この PC のシステムドライブは指定できません。' }
if (-not (Test-Path "$win\Windows\System32\winload.efi")) { throw "$win に Windows がありません。" }

$bootPart = Get-Partition -DriveLetter $BootLetter
$winPart = Get-Partition -DriveLetter $WindowsLetter
if ($bootPart.DiskNumber -ne $winPart.DiskNumber) { throw '2つのドライブが同じディスクにありません。' }
$disk = Get-Disk -Number $bootPart.DiskNumber
if ($disk.IsBoot -or $disk.IsSystem) { throw 'この PC が起動に使っているディスクは変更しません。' }
if ($disk.PartitionStyle -ne 'MBR') { throw "ディスクが MBR ではありません ($($disk.PartitionStyle))。" }
$fs = (Get-Volume -DriveLetter $BootLetter).FileSystem
if ($fs -ne 'FAT32') { throw "$boot は FAT32 ではありません ($fs)。" }

$bcd = "$boot\EFI\Microsoft\Boot\BCD"
Write-Host "手法: $Mode / 起動: $boot / Windows: $win / ディスク $($disk.Number) $($disk.FriendlyName)"
$others = Get-Partition -DiskNumber $disk.Number | Where-Object {
    $_.DriveLetter -and "$($_.DriveLetter):" -ne $boot -and (Test-Path "$($_.DriveLetter):\EFI\Microsoft\Boot\bootmgfw.efi")
}
foreach ($o in $others) {
    Write-Warning "$($o.DriveLetter): にも bootmgfw.efi があります。起動メニューでは $boot の Windows を選んでください。"
}
if (-not $Apply) {
    Write-Host "予定: bcdboot $win\Windows /s $boot /f UEFI → testsigning on → $boot だけを active"
    Write-Host '何も変更していません。実行するには -Apply を付けてください。'
    return
}

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
foreach ($f in $bcd, "$boot\EFI\Boot\bootaa64.efi") {
    if (Test-Path -LiteralPath $f) { Copy-Item -LiteralPath $f -Destination "$f.bak-$stamp" -Force }
}
& bcdboot.exe "$win\Windows" /s $boot /f UEFI
if ($LASTEXITCODE -ne 0) { throw "bcdboot が失敗しました ($LASTEXITCODE)。active は変更していません。" }
& bcdedit.exe /store $bcd /set '{default}' testsigning on
if ($LASTEXITCODE -ne 0) { throw "testsigning を設定できませんでした ($LASTEXITCODE)。active は変更していません。" }

foreach ($p in Get-Partition -DiskNumber $disk.Number) {
    if ($p.IsActive -and $p.PartitionNumber -ne $bootPart.PartitionNumber) {
        Set-Partition -DiskNumber $disk.Number -PartitionNumber $p.PartitionNumber -IsActive $false
    }
}
Set-Partition -DiskNumber $disk.Number -PartitionNumber $bootPart.PartitionNumber -IsActive $true

$active = @(Get-Partition -DiskNumber $disk.Number | Where-Object IsActive)
if ($active.Count -ne 1 -or $active[0].PartitionNumber -ne $bootPart.PartitionNumber) {
    throw 'active の状態が期待と違います。diskpart で確認してください。'
}
Write-Host "完了: $boot が active です。"
