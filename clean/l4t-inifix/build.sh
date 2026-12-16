#!/usr/bin/env bash
# usage: build.sh <edk2 checkout or dir that holds MdePkg/Include> [outdir]
# freestanding AArch64 PE build with clang + lld-link; only the EDK2 headers are used (BSD-2-Clause-Patent)
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd); EDK2=$(cd "$1" && pwd); OUT=${2:-$HERE/out}; mkdir -p "$OUT"
FLAGS="--target=aarch64-unknown-windows -ffreestanding -fno-builtin -fshort-wchar -fno-stack-protector -fno-stack-check -mno-stack-arg-probe -mgeneral-regs-only -Os -Wall -Wextra -Wno-unused-parameter -Wno-microsoft-anon-tag -I$EDK2/MdePkg/Include -I$EDK2/MdePkg/Include/AArch64 -I$HERE"
clang $FLAGS -c "$HERE/core.c" -o "$OUT/core.o"
clang $FLAGS -c "$HERE/L4tIniFix.c" -o "$OUT/L4tIniFix.o"
lld-link /subsystem:efi_application /entry:EfiMain /nodefaultlib /machine:arm64 /base:0 /filealign:512 /out:"$OUT/L4tIniFix.efi" "$OUT/L4tIniFix.o" "$OUT/core.o"
ls -l "$OUT/L4tIniFix.efi"
