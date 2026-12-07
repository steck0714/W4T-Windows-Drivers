#!/usr/bin/env bash
# Build TimerCheck.efi twice (SwitchArchTimerLib / stock ArmArchTimerLib), put both on a FAT disk image together
# with the UEFI Shell, boot it in QEMU (AArch64 virt, GICv2, Cortex-A57 = the same core and GIC as Tegra X1) and
# run both from the Shell. This tests the library logic only. It does NOT boot bl33.bin: that needs a Switch.
#
# usage: tools/timer-check/run-qemu.sh [EDK2_DIR] [PKG_PARENT_DIR] [OUT_DIR]
#   EDK2_DIR        edk2-stable202611 checkout whose BaseTools are already built   (default: work/edk2 after ./build.sh)
#   PKG_PARENT_DIR  directory that contains NintendoSwitchPkg/ (with SwitchArchTimerLib) (default: work)
#   OUT_DIR         where timer-check.img, the .efi files and the log go            (default: out/timer-check)
# needs: gcc-aarch64-linux-gnu libc6-dev-arm64-cross qemu-system-arm qemu-efi-aarch64 efi-shell-aa64 mtools dosfstools
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
EDK2=$(cd "${1:-$ROOT/work/edk2}" && pwd)
PKGS=$(cd "${2:-$ROOT/work}" && pwd)
OUT="${3:-$ROOT/out/timer-check}"; mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd)
FW=/usr/share/qemu-efi-aarch64/QEMU_EFI.fd
SHELL_EFI=/usr/share/efi-shell-aa64/shellaa64.efi
for f in "$FW" "$SHELL_EFI" "$PKGS/NintendoSwitchPkg/Library/SwitchArchTimerLib/SwitchArchTimerLib.inf"; do
  [ -f "$f" ] || { echo "missing: $f" >&2; exit 1; }
done
for t in aarch64-linux-gnu-gcc qemu-system-aarch64 mformat mcopy; do command -v $t >/dev/null || { echo "missing tool: $t" >&2; exit 1; }; done

WS=$(mktemp -d); trap 'rm -rf "$WS"' EXIT
mkdir -p "$WS/TimerCheckPkg" "$WS/Conf"; cp "$HERE"/TimerCheck.c "$HERE"/TimerCheck.inf "$HERE"/TimerCheck.dsc "$HERE"/TimerCheckPkg.dec "$WS/TimerCheckPkg/"

build_variant() { # name extra-args...
  local name=$1; shift
  rm -rf "$WS/Build"
  # CONF_PATH/EDK_TOOLS_PATH are pinned: otherwise edksetup.sh reuses a stale $EDK2/Conf/BuildEnv.sh and may not put `build` on PATH.
  ( cd "$EDK2"; set +u; export WORKSPACE=$WS PACKAGES_PATH=$EDK2:$PKGS GCC_AARCH64_PREFIX=aarch64-linux-gnu- CONF_PATH=$WS/Conf EDK_TOOLS_PATH=$EDK2/BaseTools
    . edksetup.sh >/dev/null; set -u; export PATH=$EDK2/BaseTools/BinWrappers/PosixLike:$PATH
    build -a AARCH64 -t GCC -b RELEASE -p TimerCheckPkg/TimerCheck.dsc "$@" >"$OUT/build-$name.log" 2>&1 ) \
    || { tail -30 "$OUT/build-$name.log" >&2; echo "build failed: $name" >&2; exit 1; }
  cp "$WS/Build/TimerCheck/RELEASE_GCC/AARCH64/TimerCheck.efi" "$OUT/TimerCheck-$name.efi"
  echo "built $name: $(stat -c %s "$OUT/TimerCheck-$name.efi") bytes"
}
build_variant switch
build_variant stock -D STOCK_TIMERLIB=1

# FAT image: UEFI Shell is the default boot loader, startup.nsh runs both variants.
IMG="$OUT/timer-check.img"; rm -f "$IMG"; dd if=/dev/zero of="$IMG" bs=1M count=64 status=none
mformat -i "$IMG" -F ::
mmd -i "$IMG" ::/EFI ::/EFI/BOOT
mcopy -i "$IMG" "$SHELL_EFI" ::/EFI/BOOT/BOOTAA64.EFI
mcopy -i "$IMG" "$OUT/TimerCheck-switch.efi" "$OUT/TimerCheck-stock.efi" ::/
printf '@echo -off\r\necho ===== SwitchArchTimerLib =====\r\nfs0:\\TimerCheck-switch.efi\r\necho ===== stock ArmArchTimerLib =====\r\nfs0:\\TimerCheck-stock.efi\r\necho ===== DONE =====\r\n' > "$WS/startup.nsh"
mcopy -i "$IMG" "$WS/startup.nsh" ::/startup.nsh
echo "image: $IMG"

LOG="$OUT/qemu-serial.log"; : > "$LOG"
qemu-system-aarch64 -machine virt,gic-version=2 -cpu cortex-a57 -smp 1 -m 512 \
  -bios "$FW" -nic none -display none -monitor none -serial "file:$LOG" \
  -drive if=none,file="$IMG",format=raw,id=hd -device virtio-blk-device,drive=hd &
QP=$!
for _ in $(seq 1 240); do grep -q '===== DONE =====' "$LOG" 2>/dev/null && break; kill -0 $QP 2>/dev/null || break; sleep 1; done
kill $QP 2>/dev/null || true; wait $QP 2>/dev/null || true

# the serial console is full of escape sequences; keep a readable copy
sed -e 's/\x1b\[[0-9;?]*[A-Za-z]//g' -e 's/\r//g' "$LOG" > "$OUT/qemu-serial.txt"
echo "---- results ----"; grep -E '^(=====|TimerCheck|  (CurrentEL|CNTFRQ|TimerLib)|RESULT:)' "$OUT/qemu-serial.txt" || true
grep -q '===== DONE =====' "$OUT/qemu-serial.txt" || { echo "timed out: no DONE marker (see $OUT/qemu-serial.txt)" >&2; exit 2; }
[ "$(grep -c '^RESULT: PASS' "$OUT/qemu-serial.txt")" = 2 ] || { echo "at least one variant did not PASS" >&2; exit 1; }
echo "both variants PASS"
