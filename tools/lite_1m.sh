#!/usr/bin/env bash
# Second Lite image: the same build with a 1 MiB FD (SWITCH_BIGFD=1) -> out/bl33-1.bin
# Called by build.sh after bl33.bin. Needs its WORKSPACE / PACKAGES_PATH / GCC_AARCH64_PREFIX. args: the build -D flags
set -euo pipefail
: "${WORKSPACE:?}"
OUT="$(cd "$(dirname "$0")/.." && pwd -P)/out"
B="$WORKSPACE/Build/NintendoSwitch-AARCH64"
rm -rf -- "$B"                                  # clean: the FD size changes
ARGS=("$@")
cd "$WORKSPACE/edk2"; set +u; set --; . edksetup.sh >/dev/null; set -u
build -a AARCH64 -p NintendoSwitchPkg/NintendoSwitch.dsc -t GCC -b RELEASE "${ARGS[@]}" -D SWITCH_BIGFD=1 -n "$(nproc)" > "$OUT/build-1.log"
cd "$WORKSPACE"
FV="$B/RELEASE_GCC/FV"
python3 -I NintendoSwitchPkg/Tools/make-bl33.py --fd "$FV/TEGRA210_EFI.fd" --map "$FV/FVMAIN_COMPACT.Fv.map" -o "$OUT/bl33-1.bin"
python3 -I NintendoSwitchPkg/Tools/make-bl33.py --verify "$OUT/bl33-1.bin" --map "$FV/FVMAIN_COMPACT.Fv.map"
( cd "$OUT" && sha256sum bl33-1.bin | tee bl33-1.bin.sha256 )
