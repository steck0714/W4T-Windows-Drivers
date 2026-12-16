#!/bin/bash
# Builds the desktop (tgd3d) components of mesa-switch-woa's tgd3d-vulkan branch in the
# switch-wp-nvk container, with the author's scripts:
#   kmd/   WDDM display build of the GPU driver with gated native submission
#          (tools/build.py --display --native-test-version N), unsigned
#   icd/   the matching NVK Vulkan ICD (build_icd.py)
#   umd/   tgd3d, the Direct3D 10/11 user-mode driver on Vulkan (build_tgd3d.py); CPUSYNC=1 (default)
#          builds the CPU-sync control mode, CPUSYNC=0 the GPU-bridge mode
# GPU_KHZ=460800 builds the low-power fixed GPU clock (default 729600).
# OLED_STEP_LOG_FIX=1 applies Tsunami714a's opt-in step.log patch to MESA_TGD3D
# before building. It leaves trees without the OLED file tracer unchanged.
#
#   drivers/nvk/build_desktop.sh TOOLCHAIN_DIR MESA_TGD3D OUT_DIR [N]
#
# TOOLCHAIN_DIR is ~/switch-toolchain (WDK/SDK NuGet folders, NVIDIA firmware); it is mounted at
# the same path so the git worktree MESA_TGD3D keeps working inside the container.
set -euo pipefail
T="$(cd "$1" && pwd)"; MESA="$(cd "$2" && pwd)"; mkdir -p "$3"; OUT="$(cd "$3" && pwd)"
N="${4:-201}"
HERE="$(cd "$(dirname "$0")" && pwd)"
if [ "${OLED_STEP_LOG_FIX:-0}" = 1 ]; then
    bash "$HERE/prepare_oled_trace.sh" "$MESA"
fi
docker run --rm -v "$T:$T" -v "$OUT:/out" -v "$HERE:/nvk:ro" -e T="$T" -e MESA="$MESA" -e N="$N" \
    -e JOBS="${JOBS:-6}" -e SKIP_KMD="${SKIP_KMD:-0}" -e SKIP_ICD="${SKIP_ICD:-0}" \
    -e SKIP_UMD="${SKIP_UMD:-0}" -e GPU_KHZ="${GPU_KHZ:-729600}" -e CPUSYNC="${CPUSYNC:-1}" switch-wp-nvk bash -c '
set -euo pipefail
git config --global --add safe.directory "*"
ln -sf "$(ls /opt/llvm-mingw/bin/clang-[0-9]* | head -1)" /usr/local/bin/clang-cl
# build.py runs "git --no-lazy-fetch", which the container git 2.43 does not know: drop it.
printf "#!/bin/sh\n[ \"\$1\" = --no-lazy-fetch ] && shift\nexec /usr/bin/git \"\$@\"\n" > /usr/local/bin/git
chmod +x /usr/local/bin/git
# build.py runs its host tests with -fsanitize=address,undefined; the container has no sanitizer
# runtime, so the tests run without it.
mkdir -p /opt/wrap
cat > /opt/wrap/clang <<'"'"'EOF'"'"'
#!/bin/bash
a=(); for x in "$@"; do case "$x" in -fsanitize=*|-fno-sanitize-recover*) ;; *) a+=("$x");; esac; done
exec /usr/lib/llvm-18/bin/clang "${a[@]}"
EOF
chmod +x /opt/wrap/clang
export PATH=/opt/wrap:$PATH
W=$T/wdk26100/pkg/c/Include/10.0.26100.0; S=$T/sdk26100/pkg/c/Include/10.0.26100.0
FW=$T/nvidia-l4t-firmware/x/lib/firmware/tegra21x
# Host tools for this tree.
if [ ! -x /out/host-tools/bin/mesa_clc ]; then
    rm -rf /out/host-build
    meson setup /out/host-build "$MESA" --prefix=/out/host-tools -Dbuildtype=release \
        -Dmesa-clc=enabled -Dinstall-mesa-clc=true -Dllvm=enabled -Dshared-llvm=enabled \
        -Dplatforms=[] -Dvulkan-drivers=[] -Dgallium-drivers=[] -Dglx=disabled -Degl=disabled \
        -Dgbm=disabled -Dopengl=false -Dgles1=disabled -Dgles2=disabled -Dvideo-codecs=[] \
        -Dbuild-tests=false -Dvalgrind=disabled -Dlibunwind=disabled >/out/host-setup.log
    ninja -C /out/host-build -j "$JOBS" install >/out/host-build.log
fi
export PATH=/out/host-tools/bin:$PATH
if [ "${SKIP_KMD:-0}" != 1 ]; then
    rm -rf /out/kmd
    python3 "$MESA/tegra-x1-wddm/tools/build.py" --mesa "$MESA" --wdk-include "$W" --sdk-include "$S" \
        --out /out/kmd --cc clang --clang-cl clang-cl --lib llvm-lib --link lld-link \
        --dlltool llvm-dlltool --display --native-test-version "$N" --gr-firmware "$FW" \
        --acr-firmware "$FW" --render-gpu-khz "$GPU_KHZ" >/out/kmd.log 2>&1 || { tail -30 /out/kmd.log; exit 1; }
fi
if [ "${SKIP_ICD:-0}" != 1 ]; then
rm -rf /out/icd
python3 "$MESA/src/nouveau/vulkan/nvkmd/windows/build_icd.py" --mesa "$MESA" --out /out/icd \
    --cross-file /nvk/windows-arm64.ini --cc /opt/llvm-mingw/bin/aarch64-w64-mingw32-clang --clang-cl clang-cl \
    --sdk-include "$S" --wdk-include "$W" >/out/icd.log 2>&1 || { grep -E "error|FAILED" /out/icd.log | grep -v rustfmt | head -20; exit 1; }
cp /opt/llvm-mingw/aarch64-w64-mingw32/bin/libunwind.dll /out/icd/
fi
if [ "${SKIP_UMD:-0}" != 1 ]; then
rm -rf /out/umd
python3 "$MESA/tegra-x1-wddm/tools/build_tgd3d.py" --out /out/umd --cross-file /nvk/windows-arm64.ini \
    --sdk-include "$S" --wdk-include "$W" $([ "$CPUSYNC" = 1 ] && echo --cpu-sync-control) >/out/umd.log 2>&1 || { grep -E "error|FAILED" /out/umd.log | head -20; exit 1; }
fi
ls -la /out/kmd/kit/tegragpurender /out/icd/libvulkan_nouveau.dll /out/umd/TegraGpuD3DVk.dll
'
