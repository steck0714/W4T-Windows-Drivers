#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# usage: clean/sc7check/build.sh EDK2_DIR OUT_DIR   - host test, AArch64 build, QEMU smoke test (same tools as gpuping).
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
EDK2=$(cd "$1" && pwd); mkdir -p "$2"; OUT=$(cd "$2" && pwd)
WS=$(mktemp -d); trap 'rm -rf "$WS"' EXIT
gcc -std=c11 -Wall -Wextra -Wno-unused-parameter -Werror -fsanitize=address,undefined "$HERE/sc7check.c" "$HERE/test_sc7check.c" -o "$WS/t"; "$WS/t"
mkdir -p "$WS/Sc7CheckPkg" "$WS/Conf"; cp "$HERE"/{Sc7Check.c,Sc7Check.inf,Sc7Check.dsc,sc7check.c,sc7check.h} "$WS/Sc7CheckPkg/"
( cd "$EDK2"; set +u; export WORKSPACE=$WS PACKAGES_PATH=$EDK2:$WS GCC_AARCH64_PREFIX=aarch64-linux-gnu- CONF_PATH=$WS/Conf EDK_TOOLS_PATH=$EDK2/BaseTools
  set --; . edksetup.sh >/dev/null; export PATH=$EDK2/BaseTools/BinWrappers/PosixLike:$PATH
  build -a AARCH64 -t GCC -b RELEASE -p Sc7CheckPkg/Sc7Check.dsc >"$WS/build.log" 2>&1 ) || { tail -30 "$WS/build.log"; exit 1; }
cp "$WS/Build/Sc7Check/RELEASE_GCC/AARCH64/Sc7Check.efi" "$OUT/"
# Smoke test: QEMU virt has RAM at these addresses, so the app must refuse with WRONG_SOC without any SMC.
truncate -s 64M "$WS/b.img"; mformat -i "$WS/b.img" -F -c 1 ::
mmd -i "$WS/b.img" ::/EFI ::/EFI/BOOT
mcopy -i "$WS/b.img" /usr/share/efi-shell-aa64/shellaa64.efi ::/EFI/BOOT/BOOTAA64.EFI
mcopy -i "$WS/b.img" "$OUT/Sc7Check.efi" ::/Sc7Check.efi
printf '@echo -off\r\nfs0:\r\nSc7Check.efi\r\nreset -s\r\n' > "$WS/startup.nsh"; mcopy -i "$WS/b.img" "$WS/startup.nsh" ::/startup.nsh
timeout 120 qemu-system-aarch64 -machine virt -cpu cortex-a57 -m 1024 -bios /usr/share/qemu-efi-aarch64/QEMU_EFI.fd -nic none \
  -display none -monitor none -serial null -drive if=none,file="$WS/b.img",format=raw,id=b -device virtio-blk-device,drive=b
mtype -i "$WS/b.img" ::/Sc7Check.txt | tee "$WS/log"
grep -q 'RESULT: WRONG_SOC' "$WS/log" && echo "QEMU smoke test PASS"
