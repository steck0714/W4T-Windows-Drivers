#!/usr/bin/env bash
# Rebuild the Switch OLED (HEG-001 / Aula) Windows 11 loader of DanilKhmyrov/windows-switch from source, without Docker.
# Same steps as upstream uefi/container-build.sh + uefi/build_bl33.sh (WIN11=1 ARCH=AARCH64), SD card in SDR104 as released.
# Output: out-aula/bl33-rebuilt.bin             rebuilt here from source
#         out-aula/release-v0.8.1/              upstream's released loader zip, unpacked (sha256-checked; wp11/bl33.bin = Windows 11)
#         out-aula/windows-switch-v0.8.1-source.tar.gz  the source of both (GPL-2.0, keep it with the binaries)
# Compiler differs from upstream (GCC 7.5), so it is NOT the released binary. Not run on a console.
#   SAFE=1 ./tools/aula/build_danil.sh   keeps hekate's CPU and RAM clocks (upstream SAFE_CPU=1 SAFE_RAM=1 diagnostic switches)
# needs: git python3 clang gcc-aarch64-linux-gnu gcc-9-aarch64-linux-gnu uuid-dev acpica-tools build-essential
set -euo pipefail
HERE=$(cd "$(dirname "$0")/../.." && pwd -P)
WORK="$HERE/work-aula"; OUT="$HERE/out-aula"
UPSTREAM=29ac2fc64ba6bd2ee9c67072ec68f05181dabb07   # tag v0.8.1, the release below is built from it
rm -rf -- "$WORK" "$OUT"; mkdir -p "$WORK/edk2work" "$OUT"
git clone -q https://github.com/DanilKhmyrov/windows-switch "$WORK/project"
git -C "$WORK/project" checkout -q "$UPSTREAM"
python3 -m venv "$WORK/venv" && . "$WORK/venv/bin/activate"
pip install -q setuptools   # edk2 202102 BaseTools import distutils, gone from Python 3.12
# upstream's script with its two container paths replaced; newer GCC must not turn warnings into errors
sed -e "s|/project|$WORK/project|g" -e "s|cd /work$|cd $WORK/edk2work|" -e "s|/work/basetools.log|$WORK/basetools.log|g" \
    -e 's|make -C BaseTools -j"$(nproc)"|make -C BaseTools -j"$(nproc)" EXTRA_OPTFLAGS=-Wno-error|' \
    "$WORK/project/uefi/container-build.sh" > "$WORK/container-build.sh"
# edk2 202102 does not build with current GCC (-Werror=stringop-overflow); use GCC 9 for the target code
command -v aarch64-linux-gnu-gcc-9 >/dev/null || { echo "missing gcc-9-aarch64-linux-gnu" >&2; exit 1; }
mkdir -p "$WORK/gcc9"
for t in gcc gcc-ar gcc-nm gcc-ranlib; do ln -s "$(command -v aarch64-linux-gnu-$t-9)" "$WORK/gcc9/aarch64-linux-gnu-$t"; done
for t in ld objcopy objdump nm ar ranlib strip as; do ln -s "$(command -v aarch64-linux-gnu-$t)" "$WORK/gcc9/aarch64-linux-gnu-$t" 2>/dev/null || true; done
sed -i "s|GCC5_AARCH64_PREFIX=aarch64-linux-gnu-|GCC5_AARCH64_PREFIX=$WORK/gcc9/aarch64-linux-gnu-|" "$WORK/container-build.sh"
SAFE=${SAFE:-0}
WIN11=1 ARCH=AARCH64 SAFE_CPU=$SAFE SAFE_RAM=$SAFE bash "$WORK/container-build.sh"
FD=$(ls "$WORK"/project/uefi/out/NintendoSwitch-win11*.fd)
python3 "$WORK/project/shim/build.py" chain "$FD" --clean --delay-ms 10000 --uhs sdr104 -o "$OUT/bl33-rebuilt.bin"
( cd "$OUT" && sha256sum bl33-rebuilt.bin | tee bl33-rebuilt.bin.sha256 )

git -C "$WORK/project" archive --prefix=windows-switch-v0.8.1/ -o "$OUT/windows-switch-v0.8.1-source.tar.gz" "$UPSTREAM"
ZIP="$WORK/loader.zip"
curl -fsSL --retry 3 -o "$ZIP" https://github.com/DanilKhmyrov/windows-switch/releases/download/v0.8.1/windows-switch-arm64-loader-v0.8.1.zip
echo "a806b7de8c9202d0725932e14460155443ec5a67aa5bfd538414240b22a18374  $ZIP" | sha256sum -c - >/dev/null || { echo "release zip sha256 mismatch" >&2; exit 1; }
python3 -m zipfile -e "$ZIP" "$OUT/release-v0.8.1"
echo "922b77214e80ecab3aa8907894891ae23aa8825053648ed4d45e0948bf3671ff  $OUT/release-v0.8.1/wp11/bl33.bin" | sha256sum -c - >/dev/null || { echo "release wp11/bl33.bin sha256 mismatch" >&2; exit 1; }
