#!/usr/bin/env bash
# QEMU/AArch64 test of WinxRemapDxe. usage: tools/winx-remap/run-qemu.sh [EDK2_DIR]   (default work/edk2 after ./build.sh)
# needs: gcc-aarch64-linux-gnu qemu-system-arm qemu-efi-aarch64 efi-shell-aa64 mtools dosfstools util-linux
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$(cd "$HERE/../.." && pwd)
EDK2=$(cd "${1:-$ROOT/work/edk2}" && pwd)
WS=$(mktemp -d); trap 'rm -rf "$WS"' EXIT
mkdir -p "$WS/WinxRemapPkg" "$WS/Conf"; cp -r "$HERE"/WinxRemapDxe "$HERE"/RemapCheck "$HERE"/WinxRemapTest.dsc "$WS/WinxRemapPkg/"
( cd "$EDK2"; set +u; export WORKSPACE=$WS PACKAGES_PATH=$EDK2:$WS GCC_AARCH64_PREFIX=aarch64-linux-gnu- CONF_PATH=$WS/Conf EDK_TOOLS_PATH=$EDK2/BaseTools
  set --; . edksetup.sh >/dev/null; export PATH=$EDK2/BaseTools/BinWrappers/PosixLike:$PATH
  build -a AARCH64 -t GCC -b RELEASE -p WinxRemapPkg/WinxRemapTest.dsc >"$WS/build.log" 2>&1 ) || { tail -30 "$WS/build.log"; exit 1; }
B=$WS/Build/WinxRemapTest/RELEASE_GCC/AARCH64
mkdir -p "$ROOT/out"; cp "$B/WinxRemapDxe.efi" "$ROOT/out/WinxRemapDxe.efi"
printf 'BCD-OK' > "$WS/bcd"

fatal() { echo "FAIL: $*" >&2; [ -f "$WS/serial.txt" ] && grep -E 'RESULT|WinxRemap|=====' "$WS/serial.txt"; exit 1; }
run_case() { # $1 = name, $2 = yes|no (a root \EFI already exists), $3 = yes|no (load the driver)
  local d="$WS/sd.img" boot="$WS/boot.img" o='-i '"$WS/sd.img@@1M"
  rm -f "$d" "$boot"; truncate -s 128M "$d"; echo 'start=2048, type=c, bootable' | sfdisk -q "$d"
  mformat $o -F -c 1 -T $(( (128*2048) - 2048 )) ::
  mmd $o ::/switchroot ::/switchroot/winx ::/switchroot/winx/windows ::/switchroot/winx/windows/EFI \
      ::/switchroot/winx/windows/EFI/BOOT ::/switchroot/winx/windows/EFI/Microsoft ::/switchroot/winx/windows/EFI/Microsoft/Boot
  mcopy $o "$B/RemapCheck.efi" ::/switchroot/winx/windows/EFI/BOOT/BOOTAA64.EFI
  mcopy $o "$WS/bcd" ::/switchroot/winx/windows/EFI/Microsoft/Boot/BCD
  if [ $2 = yes ]; then mmd $o ::/EFI ::/EFI/keep; fi
  truncate -s 64M "$boot"; mformat -i "$boot" -F -c 1 ::
  mmd -i "$boot" ::/EFI ::/EFI/BOOT
  mcopy -i "$boot" /usr/share/efi-shell-aa64/shellaa64.efi ::/EFI/BOOT/BOOTAA64.EFI
  mcopy -i "$boot" "$B/WinxRemapDxe.efi" ::/WinxRemapDxe.efi
  { printf '@echo -off\r\n'
    printf 'for %%a in fs0 fs1 fs2\r\n if exist %%a:\\WinxRemapDxe.efi then\r\n  if %s == yes then\r\n   load %%a:\\WinxRemapDxe.efi\r\n  endif\r\n endif\r\nendfor\r\n' "$3"
    printf 'for %%a in fs0 fs1 fs2\r\n if exist %%a:\\switchroot\\winx\\windows\\EFI\\BOOT\\BOOTAA64.EFI then\r\n  %%a:\\switchroot\\winx\\windows\\EFI\\BOOT\\BOOTAA64.EFI\r\n endif\r\nendfor\r\n'
    printf 'echo ===== DONE =====\r\n'; } > "$WS/startup.nsh"
  mcopy -i "$boot" "$WS/startup.nsh" ::/startup.nsh
  : > "$WS/serial.log"
  qemu-system-aarch64 -machine virt -cpu cortex-a57 -m 512 -bios /usr/share/qemu-efi-aarch64/QEMU_EFI.fd -nic none \
    -display none -monitor none -serial "file:$WS/serial.log" \
    -drive if=none,file="$boot",format=raw,id=b -device virtio-blk-device,drive=b,bootindex=0 \
    -drive if=none,file="$d",format=raw,id=s -device virtio-blk-device,drive=s,bootindex=1 & local q=$!
  for _ in $(seq 1 90); do grep -q '===== DONE =====' "$WS/serial.log" && break; sleep 1; done
  kill $q; wait $q 2>/dev/null || true
  sed -e 's/\x1b\[[0-9;?=]*[A-Za-z]//g' -e 's/\r//g' "$WS/serial.log" > "$WS/serial.txt"
  echo "== case: $1"; grep -E 'RESULT|^WinxRemap' "$WS/serial.txt" || fatal "no output"
  dd if="$d" of="$WS/part.img" bs=1M skip=1 status=none
  fsck.fat -n "$WS/part.img" >"$WS/fsck.log" 2>&1 || { cat "$WS/fsck.log"; fatal "$1: fsck"; }
  echo "   root after run: $(mdir $o -b :: | tr '\n' ' ')"
  if [ $3 = yes ]; then mdir $o -b :: | grep -qi 'created.txt' || fatal "$1: file written during the overlay was lost"; fi
  if [ $2 = no ]; then ! mdir $o -b :: | grep -qi '::/EFI' || fatal "$1: fake EFI entry reached the disk"
  else mdir $o -b ::/EFI | grep -qi 'keep' || fatal "$1: original \\EFI lost"; fi
}
run_case "control: no driver, no root EFI" no no;  grep -q 'RESULT: NOTFOUND' "$WS/serial.txt" || fatal "control should not find BCD"
run_case "driver, no root EFI" no yes;             grep -q 'RESULT: FOUND BCD content=BCD-OK' "$WS/serial.txt" || fatal "BCD not found"
grep -q 'RESULT: write Success' "$WS/serial.txt" || fatal "write"
run_case "control: no driver, root EFI exists" yes no; grep -q 'RESULT: NOTFOUND' "$WS/serial.txt" || fatal "control should not find BCD"
run_case "driver, root EFI exists" yes yes;        grep -q 'RESULT: FOUND BCD content=BCD-OK' "$WS/serial.txt" || fatal "BCD not found"
echo "ALL 4 CASES PASS"
