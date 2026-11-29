#!/usr/bin/env python3
"""Copy the NintendoSwitchPkg files the build reads (modules named by DSC/FDF, Include/, ACPI, tools, prebuilt FS drivers)."""
import re, os, shutil, glob, sys
work = os.path.abspath(sys.argv[1]); out = os.path.abspath(sys.argv[2])
root = work + '/NintendoSwitchPkg/'
keep = set(glob.glob(root + 'Include/**/*', recursive=True))
texts = ''.join(open(root + n, errors='ignore').read() for n in ['NintendoSwitch.dsc', 'NintendoSwitch.fdf', 'CommonFdf.fdf.inc'])
for i in set(re.findall(r'NintendoSwitchPkg/([A-Za-z0-9_./\-]+\.inf)', texts)):
    keep.update(glob.glob(os.path.dirname(root + i) + '/**/*', recursive=True))
for f in set(re.findall(r'NintendoSwitchPkg/([A-Za-z0-9_./\-]+\.(?:efi|bin|ffs|sct|rom|txt|asl|aslc))', texts)):
    if os.path.isfile(root + f): keep.add(root + f)
keep.update(glob.glob(root + 'efi_drivers/efifs-1.13-aa64/*'))
for pat in ['AcpiTables/**/*', 'OperatingSystems/**/*', 'Platforms/**/*', 'Tools/**/*', 'PrePi/**/*', '*.dsc', '*.fdf', '*.inc', '*.dec', '*.md']:
    keep.update(glob.glob(root + pat, recursive=True))
keep = {p for p in keep if os.path.isfile(p)}
shutil.rmtree(out, ignore_errors=True)
for p in sorted(keep):
    d = os.path.join(out, 'NintendoSwitchPkg', os.path.relpath(p, root)); os.makedirs(os.path.dirname(d), exist_ok=True); shutil.copy2(p, d)
print(len(keep), 'files')
