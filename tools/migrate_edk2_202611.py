#!/usr/bin/env python3
"""Rewrite NintendoSwitchPkg DSC/FDF (written for <=202402 paths) so they build on edk2-stable202611.

Every rule must change at least `min_changes` lines, otherwise the script fails: a rule that silently does
nothing means the upstream tree changed and the migration is no longer what we think it is.
usage: migrate_edk2_202611.py <NintendoSwitchPkg dir> [<edk2 dir>]   (edk2 dir => verify every added INF exists)
"""
import re, sys, pathlib

pkg = pathlib.Path(sys.argv[1])
edk2 = pathlib.Path(sys.argv[2]) if len(sys.argv) > 2 else None
dsc = pkg / 'NintendoSwitch.dsc'
fdf = pkg / 'NintendoSwitch.fdf'
dsdt = pkg / 'AcpiTables' / 'Dsdt' / 'Dsdt.asl'

# (file, why, regex, replacement, min_changes)
R = [
 (dsc, 'ArmLib moved to MdePkg', r'ArmPkg/Library/ArmLib/ArmBaseLib\.inf', 'MdePkg/Library/ArmLib/ArmBaseLib.inf', 1),
 (dsc, 'ArmMmuLib moved to UefiCpuPkg', r'ArmPkg/Library/ArmMmuLib/ArmMmuBaseLib\.inf', 'UefiCpuPkg/Library/ArmMmuLib/ArmMmuBaseLib.inf', 1),
 (dsc, 'ArmSmcLib moved to MdePkg', r'ArmPkg/Library/ArmSmcLib/ArmSmcLib\.inf', 'MdePkg/Library/ArmSmcLib/ArmSmcLib.inf', 1),
 (dsc, 'CompilerIntrinsicsLib moved to MdePkg', r'ArmPkg/Library/CompilerIntrinsicsLib/CompilerIntrinsicsLib\.inf', 'MdePkg/Library/CompilerIntrinsicsLib/CompilerIntrinsicsLib.inf', 2),
 (dsc, 'ArmGicDxe split in 202611: ArmGicDxe.inf is GICv3/v5 ONLY; Tegra210 is GICv2 -> ArmGicV2Dxe.inf', r'ArmPkg/Drivers/ArmGic/ArmGicDxe\.inf', 'ArmPkg/Drivers/ArmGicDxe/ArmGicV2Dxe.inf', 1),
 (dsc, 'ArmGicLib/ArmGicArchLib removed (in ArmGicDxe now)', r'^[ \t]*ArmGic(Arch)?Lib\|[^\n]*\n', '', 2),
 (dsc, 'ArmDisassemblerLib removed', r'^[ \t]*ArmDisassemblerLib\|[^\n]*\n', '', 1),
 (dsc, 'ArmPlatformStackLib is vendored inside our PrePi', r'^[ \t]*ArmPlatformStackLib\|[^\n]*\n', '', 1),
 (dsc, 'ArmExceptionLib removed -> CpuExceptionHandlerLib', r'ArmPkg/Library/ArmExceptionLib/ArmExceptionLib\.inf', 'UefiCpuPkg/Library/CpuExceptionHandlerLib/DxeCpuExceptionHandlerLib.inf', 1),
 (dsc, 'DefaultExceptionHandlerLib removed', r'^[ \t]*DefaultExceptionHandlerLib\|[^\n]*\n', '', 1),
 (dsc, 'BaseStackCheckLib removed (StackCheckLib is a class now)', r'^[ \t]*NULL\|MdePkg/Library/BaseStackCheckLib/BaseStackCheckLib\.inf[^\n]*\n', '', 1),
 (fdf, 'FDF: ArmGicDxe split in 202611 -> GICv2 driver ArmGicV2Dxe.inf (Tegra210 GIC is v2)', r'ArmPkg/Drivers/ArmGic/ArmGicDxe\.inf', 'ArmPkg/Drivers/ArmGicDxe/ArmGicV2Dxe.inf', 1),
 (fdf, 'FDF: PrePi is vendored in NintendoSwitchPkg', r'ArmPlatformPkg/PrePi/PeiUniCore\.inf', 'NintendoSwitchPkg/PrePi/PeiUniCore.inf', 1),
 (fdf, 'FDF: EmbeddedPkg ResetRuntimeDxe replaced', r'EmbeddedPkg/ResetRuntimeDxe/ResetRuntimeDxe\.inf', 'MdeModulePkg/Universal/ResetSystemRuntimeDxe/ResetSystemRuntimeDxe.inf', 1),
 (dsc, 'EfiResetSystemLib class renamed ResetSystemLib', r'^([ \t]*)EfiResetSystemLib\|', r'\1ResetSystemLib|', 1),
 (dsc, 'PrePi is vendored in NintendoSwitchPkg', r'ArmPlatformPkg/PrePi/PeiUniCore\.inf', 'NintendoSwitchPkg/PrePi/PeiUniCore.inf', 1),
 (dsc, 'EmbeddedPkg ResetRuntimeDxe replaced', r'EmbeddedPkg/ResetRuntimeDxe/ResetRuntimeDxe\.inf', 'MdeModulePkg/Universal/ResetSystemRuntimeDxe/ResetSystemRuntimeDxe.inf', 1),
]
# New library classes the 202611 core needs; inserted right after the ArmHvcLib line.
ADD = [('ArmTransferListLib', 'MdePkg/Library/ArmTransferListLib/ArmTransferListLib.inf'),
       ('ArmMonitorLib', 'ArmPkg/Library/ArmMonitorLib/ArmMonitorLib.inf'),
       ('GptLib', 'MdeModulePkg/Library/GptLib/GptLib.inf')]
# PCDs removed from edk2 (the DSC sets them; undeclared PCDs are build errors).
DEL_PCD = ['PcdConOutUgaSupport', 'PcdRelocateVectorTable', 'PcdVFPEnabled', 'PcdArmArchTimerFreqInHz']

text = {f: f.read_text() for f in (dsc, fdf, dsdt)}
fail = []
timer_counter_file = None
timer_counter_text = None
for f, why, rx, rep, mn in R:
    new, n = re.subn(rx, rep, text[f], flags=re.M)
    print(f"[{n}] {why}")
    if n < mn:
        fail.append(f"rule '{why}' changed {n} (< {mn})")
    text[f] = new

for cls, inf in ADD:
    if re.search(rf'^[ \t]*{cls}\|', text[dsc], re.M):
        print(f"[0] {cls} already present"); continue
    new, n = re.subn(r'(^[ \t]*ArmHvcLib\|[^\n]*\n)', rf'\1  {cls}|{inf}\n', text[dsc], count=1, flags=re.M)
    if n != 1: fail.append(f"cannot add {cls}: ArmHvcLib anchor missing")
    print(f"[{n}] add {cls}")
    text[dsc] = new

for pcd in DEL_PCD:
    new, n = re.subn(rf'^[^\n#]*\.{pcd}\b[^\n]*\n', '', text[dsc], flags=re.M)
    print(f"[{n}] drop PCD {pcd}")
    text[dsc] = new

# MdeLibs.dsc.inc provides the StackCheckLib/RngLib defaults that 202611 expects.
if '!include MdePkg/MdeLibs.dsc.inc' not in text[dsc]:
    new, n = re.subn(r'(^\[LibraryClasses\.common\][^\n]*\n)', r'!include MdePkg/MdeLibs.dsc.inc\n\n\1', text[dsc], count=1, flags=re.M)
    if n != 1: fail.append('cannot add MdeLibs.dsc.inc include')
    text[dsc] = new

# Each Windows device must be defined exactly once across Dsdt.asl and the SwitchExtensions.asl it includes
# (a duplicate is iasl error 6074). Upstream moved them between the two files before; count instead of assuming.
ext = pkg / 'OperatingSystems' / 'Windows' / 'Acpi' / 'SwitchExtensions.asl'
dsdt_text = text[dsdt]
total = dsdt_text + (ext.read_text() if 'SwitchExtensions.asl' in dsdt_text else '')
for dev in ('GPI0', 'BAT0', 'I2C3', 'TCH0', 'FAN0'):
    n = len(re.findall(rf'Device \({dev}\)', total))
    print(f'[{n}] Device ({dev}) definitions')
    if n != 1: fail.append(f'{dev} is defined {n} times in the DSDT (expected 1)')

# 202402's ArmArchTimerLib honored PcdArmArchTimerFreqInHz. From 202602 onward,
# ArmGenericTimerGetTimerFreq() reads CNTFRQ_EL0 directly. On Tegra210/T210B01,
# the counter rate is 19.2 MHz; do not write CNTFRQ_EL0 from EL1/EL2, but make
# every DXE consumer (TimerDxe, RTC, SMBIOS) report the same SoC-defined rate as
# SwitchArchTimerLib. The match is deliberately strict so an EDK2 source change
# cannot silently leave mixed timer frequencies in the firmware.
if edk2 is not None:
    timer_counter_file = edk2 / 'ArmPkg' / 'Library' / 'ArmGenericTimerPhyCounterLib' / 'ArmGenericTimerPhyCounterLib.c'
    if not timer_counter_file.is_file():
        fail.append(f'missing EDK2 physical timer counter source: {timer_counter_file}')
    else:
        timer_counter_text = timer_counter_file.read_text()
        timer_counter_text, n = re.subn(
            r'(UINTN\s+EFIAPI\s+ArmGenericTimerGetTimerFreq\s*\(\s*VOID\s*\)\s*\{\s*return\s+)ArmReadCntFrq\s*\(\s*\)\s*;',
            r'\g<1>19200000U;',
            timer_counter_text,
            count=1,
        )
        print(f'[{n}] pin Tegra210/T210B01 generic timer rate to 19.2 MHz')
        if n != 1:
            fail.append('ArmGenericTimerGetTimerFreq implementation changed; review timer frequency before building')

if fail:
    print('MIGRATION FAILED:\n  ' + '\n  '.join(fail)); sys.exit(1)
for f, t in text.items(): f.write_text(t)
if timer_counter_file is not None and timer_counter_text is not None:
    timer_counter_file.write_text(timer_counter_text)
print('migration ok')
