#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
# usage: clean/gpuping/build.sh [EDK2_DIR] [OUT_DIR]   - host test, AArch64 build, QEMU smoke test.
# Needs only EDK2 (MdePkg + BaseTools); nothing from NintendoSwitchPkg is compiled in.
# tools: gcc gcc-aarch64-linux-gnu uuid-dev qemu-system-arm qemu-efi-aarch64 efi-shell-aa64 mtools
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$(cd "$HERE/../.." && pwd)
EDK2=$(cd "${1:-$ROOT/work/edk2}" && pwd); mkdir -p "${2:-$ROOT/out}"; OUT=$(cd "${2:-$ROOT/out}" && pwd)
WS=$(mktemp -d); trap 'rm -rf "$WS"' EXIT
gcc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined "$HERE/gpuping.c" "$HERE/privring.c" "$HERE/pmu.c" "$HERE/dma.c" "$HERE/test_gpuping.c" -o "$WS/t"; "$WS/t"
mkdir -p "$WS/GpuPingPkg" "$WS/Conf"; cp "$HERE"/{GpuPing.c,GpuPing.inf,GpuPing.dsc,gpuping.c,gpuping.h,privring.c,pmu.c,dma.c} "$WS/GpuPingPkg/"
( cd "$EDK2"; set +u; export WORKSPACE=$WS PACKAGES_PATH=$EDK2:$WS GCC_AARCH64_PREFIX=aarch64-linux-gnu- CONF_PATH=$WS/Conf EDK_TOOLS_PATH=$EDK2/BaseTools
  set --; . edksetup.sh >/dev/null; export PATH=$EDK2/BaseTools/BinWrappers/PosixLike:$PATH
  build -a AARCH64 -t GCC -b RELEASE -p GpuPingPkg/GpuPing.dsc >"$WS/build.log" 2>&1 ) || { tail -30 "$WS/build.log"; exit 1; }
cp "$WS/Build/GpuPing/RELEASE_GCC/AARCH64/GpuPing.efi" "$OUT/"
# The cache maintenance must really be in the binary (it was silently empty up to 0.9.6).
aarch64-linux-gnu-objdump -d "$OUT/GpuPing.efi" >"$WS/dis"; grep -qE 'dc[[:space:]]+civac' "$WS/dis" || { echo "GpuPing.efi has no dc civac"; exit 1; }
# Smoke test: QEMU virt has RAM at these addresses, so the app must refuse with WRONG_SOC and write its log.
truncate -s 64M "$WS/b.img"; mformat -i "$WS/b.img" -F -c 1 ::
mmd -i "$WS/b.img" ::/EFI ::/EFI/BOOT
mcopy -i "$WS/b.img" /usr/share/efi-shell-aa64/shellaa64.efi ::/EFI/BOOT/BOOTAA64.EFI
mcopy -i "$WS/b.img" "$OUT/GpuPing.efi" ::/GpuPing.efi
printf '@echo -off\r\nfs0:\r\nGpuPing.efi go\r\nreset -s\r\n' > "$WS/startup.nsh"; mcopy -i "$WS/b.img" "$WS/startup.nsh" ::/startup.nsh
timeout 120 qemu-system-aarch64 -machine virt -cpu cortex-a57 -m 1024 -bios /usr/share/qemu-efi-aarch64/QEMU_EFI.fd -nic none \
  -display none -monitor none -serial null -drive if=none,file="$WS/b.img",format=raw,id=b -device virtio-blk-device,drive=b
mtype -i "$WS/b.img" ::/GpuPing.txt | tee "$WS/log"
grep -q 'GpuPing 0.9.15 (go)' "$WS/log" && grep -q 'RESULT: WRONG_SOC' "$WS/log" && echo "QEMU smoke test PASS"
