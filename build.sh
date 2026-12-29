#!/usr/bin/env bash
# winx-bl33-builder: builds bl33.bin for Nintendo Switch (Erista first) from scratch on edk2-stable202611.
#   - every run deletes work/ and downloads everything again. There is NO cache and NO skip branch.
#   - any failed download / failed patch / no-op migration rule stops the build.
# usage: ./build.sh [--ehci] [--ehci-irq] [--boot-log] [--ram-4g] [--no-handoff] [--verbose-init] [--win-landscape] [--iowa|--aula] [--no-fsdrv] [--woa] [--fast-init] [--sd-fast] [--erista-gpu] [--erista-gpu-display] [--erista-dock] [--erista-wifi] [--erista-hayato-wifi] [--erista-hayato-gpu] [--joycon] [--ruje-uefi] [--hayato-extras] [--hayato-touch] [--gpu-probe] [--skip-patch=NNNN]   (needs: git python3 gcc-aarch64-linux-gnu acpica-tools uuid-dev build-essential)
#   default : (Erista) same as --woa: hayato41200's board bring-up (UsbPowerAuditDxe) powers and clocks the SWOA
#             devices, and the boot manager waits for it to finish before Windows starts. xHCI needs
#             \tegra21x_xusb_firmware on the ESP; without it UEFI falls back to EHCI and Windows is shown EHC0
#             instead of XHC0. Windows starts in the panel-native portrait framebuffer.
#   --ehci         : previous default: EHCI only (USB keyboard in UEFI and Windows, no XUSB firmware), no SWOA devices.
#   --no-handoff   : board bring-up, but without tools/hayato_handoff.py (to isolate slowness).
#   --win-landscape: hand Windows a 1280x720 framebuffer (DC column scan; opt-in).
#   --win-portrait : panel-native 720x1280 framebuffer (default).
#   --ruje-uefi    : build NintendoSwitchPkg from ruje0504-2/winx (hdh001-hekate-sd) MERGED with steck0714/winx instead of
#                    steck0714/winx alone. ruje is ahead (B01 UsbPrepare, board detect, JoyCon/Aula/Iowa ACPI, GPU power ASL,
#                    wifi 0.5.8 records). Nothing of steck's is dropped; a merge conflict stops the build.
#   --hayato-extras: also build hayato41200/Windows-for-Switch SwitchMenuApp (boot menu app). Copied only if absent.
#   --hayato-touch : use hayato41200 SwitchTouchDxe INSTEAD of TouchPanelDxe in the FV (never both: same FTM4, same FIFO).
#   --gpu-probe  : also build GpuProbe.efi and XusbProbe.efi (read-only PMC/CAR/PMIC dumps for the GPU and XUSB bring-up; copied to out/).
#   --sd-fast      : SdMmcDxe 50 MHz high-speed with 25 MHz read recovery and verified high-speed re-entry + 256 KiB requests / Auto CMD12 (patches 0016/0022/0023/0024; untested on hardware).
#   --erista-gpu-display : --erista-gpu plus panel resources on SWOA0F02 (TegraGpu display package). Untested on hardware.
#   --erista-dock  : Erista + genuine dock display. Implies --ruje-uefi --woa --erista-gpu. Untested on hardware.
#   --erista-hayato-wifi : on-board Wi-Fi hand-off from hayato41200 (tools/hayato_wifi.py, ACPI\SWOA0D01 for switchwlan.sys). Not with --ruje-uefi / --erista-wifi. Untested on hardware.
#   --erista-hayato-gpu  : hayato41200 DSDT nodes DISP (SWOA0E01) and GPU0 (SWOA0F01) for switchdisplay.sys / switchgpu.sys (tools/hayato_display.py). With --erista-gpu only DISP is added, next to SWOA0F02 (TegraGpu.sys). Untested on hardware.
#   --erista-wifi  : internal Wi-Fi hand-off for T210 (SWITCH_WIFI_ERISTA). Combine with --erista-dock. Untested on hardware.
#   --joycon       : detachable Joy-Con ACPI profile (SWITCH_JOYCON, fan duty 76). Implies --ruje-uefi --woa --erista-gpu. Untested on hardware.
#   --winx-rev=SHA : fetch steck0714/winx at exactly this full commit (with --ruje-uefi: the commit that is merged into the ruje tree; default 2a081e2).
#   --lite         : Switch Lite (HDH-001 / T214 Hoag) firmware: the ruje0504-2/winx Lite profile (SWITCH_LITE_* flags, no EHCI/xHCI). Writes bl33.bin (921600 B) and bl33-1.bin (1 MiB).
#                    Implies --ruje-uefi. Needs the SD card's winarm-target.h: --lite-target=/path/to/winarm-target.h (generated from YOUR card with
#                    WindowsDrivers/t214/Hoag/drivers/Tegra210Sdhc/winarm/configure-target.py), or --lite-unbound for a COMPILE CHECK ONLY
#                    (output is out/bl33.bin + out/DO-NOT-FLASH.txt, matches no card, do not flash). Not combinable with --erista-*, --joycon, --woa.
#                    Downloads the NTFS-3G UEFI 1.9 read-only driver (sha256-checked). bl31.bin and the hekate ini are not built here. Untested on hardware.
#   --iowa / --aula : COMPILE CHECK ONLY for HAC-001-01 (SWITCH_BOARD_MARIKO) / HEG-001 (SWITCH_BOARD_OLED). Board profile flag only
#                    (no EHCI/xHCI/SWOA/GPU flags). Implies --ruje-uefi. Writes out/DO-NOT-FLASH.txt. Not combinable with other board options.
#                    --aula also writes out/official/ (DanilKhmyrov v0.8.1: released loader, source, rebuild; see tools/aula/build_danil.sh).
#   --skip-patch=NNNN : bisect helper, skip patch NNNN (repeatable).
#   --woa   : (default on Erista) TianoCore XhciDxeTegra + UsbPowerAuditDxe; on xHCI failure it logs and starts EhciDxeTegra.
#             Needs \tegra21x_xusb_firmware on the ESP; also copies out/XhciDxeTegra.efi.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd -P)
WORK="$HERE/work"; OUT="$HERE/out"
EDK2_TAG=edk2-stable202611
RUJE_STECK_BASE=2a081e25012cacfa6194238d30c089770a7bebda   # steck0714/winx merge #14, the last commit before the patches were folded in
EFIFS_TAG=v1.13;  EFIFS_COMMIT=0f1b63b92f61f23fe17697d24df7164f1d13fa1f
GRUB_SHA=f10ad08fa2a02dce95774c1b5caee38254b30531
GNUEFI_SHA=3cf072ace613e4459a0308b06309f4072cf4aa36
SKIP_PATCHES=""; WINX_REV=""; LITE=0; LITE_TARGET=""; LITE_UNBOUND=0; FSDRV=1; WOA=0; ERISTA_BOARD=0; ERISTA_GPU=0; RUJE_UEFI=0; HAYATO_EXTRAS=0; HAYATO_TOUCH=0; GPU_PROBE=0; FAST_INIT=0; SD_FAST=0; ERISTA_DOCK=0; ERISTA_WIFI=0; HAYATO_WIFI=0; HAYATO_GPU=0; ERISTA_PANEL=0; JOYCON=0; WIN_LANDSCAPE=0; WIN_PORTRAIT=0; EHCI=0; EHCI_IRQ=0; BOOT_LOG=0; RAM_4G=0; NO_HANDOFF=0; VERBOSE_INIT=0; B01=""
for a in "$@"; do
  case "$a" in
    --no-fsdrv) FSDRV=0 ;;
    --iowa|--aula) if [ -n "$B01" ] && [ "$B01" != "${a#--}" ]; then echo "use only one of --iowa / --aula" >&2; exit 1; fi; B01="${a#--}"; RUJE_UEFI=1 ;;
    --lite)       LITE=1; RUJE_UEFI=1 ;;
    --lite-target=*) LITE_TARGET="${a#--lite-target=}" ;;
    --lite-unbound)  LITE_UNBOUND=1 ;;
    --winx-rev=*) WINX_REV="${a#--winx-rev=}" ;;   # pin steck0714/winx to a full commit sha (e.g. the pre-patch base 2a081e2... for --skip-patch bisecting)
    --skip-patch=*) SKIP_PATCHES="$SKIP_PATCHES ${a#--skip-patch=}" ;;   # bisect: e.g. --skip-patch=0001
    --woa)      WOA=1 ;;
    --no-handoff) NO_HANDOFF=1 ;;   # isolation: board bring-up without hayato41200 clock/PMIC/pinmux changes
    --ram-4g)   RAM_4G=1 ;;   # test build: keep the RAM above 4 GiB away from the OS (0xFE with EHCI and xHCI)
    --ehci-irq)   EHCI_IRQ=1 ;;     # opt-in: also disable USB1 wrapper interrupts at ExitBootServices (unverified)
    --boot-log)   BOOT_LOG=1 ;;     # diagnosis: append the board bring-up log to \winx-boot.log on the SD card (slow)
    --ehci)     EHCI=1 ;;   # old Erista default: EHCI only, no board bring-up, no SWOA devices
    --ruje-uefi)  RUJE_UEFI=1 ;;
    --hayato-extras) HAYATO_EXTRAS=1 ;;
    --hayato-touch)  HAYATO_TOUCH=1 ;;
    --gpu-probe)     GPU_PROBE=1 ;;
    --win-landscape) WIN_LANDSCAPE=1 ;;   # opt-in: 1280x720 linear GOP for the OS loader via DC column scan
    --win-portrait)  WIN_PORTRAIT=1 ;;    # default: panel-native 720x1280 GOP for the OS loader
    --sd-fast)       SD_FAST=1 ;;     # SdMmcDxe: up to 256 KiB requests + Auto CMD12 (faster UEFI-side reads; untested on hardware)
    --verbose-init)  VERBOSE_INIT=1 ;; # keep the board bring-up log and the periodic xHCI report on screen (slow)
    --fast-init)     FAST_INIT=1 ;;   # UsbPowerAuditDxe board bring-up 0.5 s after load instead of 10 s (needs --woa; untested on hardware)
    --erista-dock) ERISTA_DOCK=1; ERISTA_BOARD=1; RUJE_UEFI=1; WOA=1; ERISTA_GPU=1 ;;   # Erista + genuine dock display (ruje0504-2 tree: SWITCH_ERISTA_DISPLAY + SWITCH_DOCK_DISPLAY); needs the ruje base, so it implies --ruje-uefi --woa --erista-gpu. Untested on hardware
    --joycon) JOYCON=1; ERISTA_BOARD=1; RUJE_UEFI=1; WOA=1; ERISTA_GPU=1 ;;   # detachable Joy-Con on Erista (ruje tree SWITCH_JOYCON ACPI + FanDxe 5V rail; fan duty 76). Implies --ruje-uefi --woa --erista-gpu. Untested on hardware
    --erista-hayato-wifi) HAYATO_WIFI=1 ;;   # on-board Wi-Fi as hayato41200 R404/R405 does it (ACPI\SWOA0D01, switchwlan.sys); default base + WOA only. Untested on hardware
    --erista-wifi) ERISTA_WIFI=1; ERISTA_BOARD=1 ;;   # internal Wi-Fi hand-off for T210 (SWITCH_WIFI_ERISTA, ruje tree; combine with --erista-dock). USB Wi-Fi dongles need no flag: they work through the xHCI stack (--woa)
    --erista-hayato-gpu) HAYATO_GPU=1 ;;   # panel + GPU devices as hayato41200 (ACPI\SWOA0E01 / SWOA0F01: switchdisplay.sys, switchgpu.sys). With --erista-gpu: DISP only. Untested on hardware
    --erista-gpu-display) ERISTA_PANEL=1; ERISTA_GPU=1; ERISTA_BOARD=1 ;;   # TegraGpu owns the internal panel
    --erista-gpu) ERISTA_GPU=1; ERISTA_BOARD=1 ;;   # selects the T210/Icosa profile and adds ACPI\SWOA0F02; see tools/erista-gpu
    *) echo "unknown option: $a" >&2; exit 1 ;;
  esac
done

# Defaults (hayato41200 based): Erista runs the board bring-up before Windows.
if [ "$EHCI" = 1 ] && { [ "$WOA" = 1 ] || [ "$LITE" = 1 ] || [ -n "$B01" ]; }; then
  echo "--ehci is the Erista EHCI-only profile; do not combine it with --woa, --erista-dock, --joycon, --lite, --iowa or --aula" >&2; exit 1
fi
if [ "$WIN_PORTRAIT" = 1 ] && [ "$WIN_LANDSCAPE" = 1 ]; then echo "use either --win-landscape or --win-portrait" >&2; exit 1; fi

if [ -n "$B01" ]; then
  if [ "$LITE$ERISTA_BOARD$WOA$FAST_INIT$HAYATO_EXTRAS$HAYATO_TOUCH$GPU_PROBE$WIN_LANDSCAPE" != 00000000 ]; then
    echo "--$B01 is a compile check of the board profile only; do not combine it with --lite, --erista-*, --joycon, --woa, --fast-init, --hayato-*, --gpu-probe or --win-landscape" >&2; exit 1
  fi
  FSDRV=0
fi
if [ "$LITE" = 1 ]; then
  if [ "$ERISTA_BOARD" = 1 ] || [ "$WOA" = 1 ] || [ "$JOYCON" = 1 ] || [ "$ERISTA_DOCK" = 1 ] || [ "$ERISTA_WIFI" = 1 ] || [ "$FAST_INIT" = 1 ]; then
    echo "--lite cannot be combined with --erista-*, --joycon, --woa or --fast-init (build the Erista and Lite images separately)" >&2; exit 1
  fi
  if [ -n "$LITE_TARGET" ] && [ "$LITE_UNBOUND" = 1 ]; then echo "use either --lite-target=FILE or --lite-unbound, not both" >&2; exit 1; fi
  if [ -z "$LITE_TARGET" ] && [ "$LITE_UNBOUND" != 1 ]; then
    echo "--lite needs the card header: --lite-target=/path/to/winarm-target.h (generate it from your SD card with configure-target.py), or --lite-unbound for a compile check only" >&2; exit 1
  fi
  if [ -n "$LITE_TARGET" ] && [ ! -f "$LITE_TARGET" ]; then echo "--lite-target: no such file: $LITE_TARGET" >&2; exit 1; fi
  [ -z "$LITE_TARGET" ] || LITE_TARGET=$(cd "$(dirname "$LITE_TARGET")" && pwd -P)/$(basename "$LITE_TARGET")
  [ -z "$LITE_TARGET" ] || python3 -I "$HERE/tools/lite_target.py" check "$LITE_TARGET"
  FSDRV=0
elif [ -n "$LITE_TARGET" ] || [ "$LITE_UNBOUND" = 1 ]; then
  echo "--lite-target / --lite-unbound only make sense with --lite" >&2; exit 1
fi
if [ "$WIN_LANDSCAPE" = 1 ] && [ "$ERISTA_DOCK" = 1 ]; then
  echo "--win-landscape is for the internal panel only; do not combine with --erista-dock" >&2; exit 1
fi
if [ "$EHCI$LITE" = 00 ] && [ -z "$B01" ]; then WOA=1; fi
if [ "$ERISTA_PANEL" = 1 ] && [ "$HAYATO_GPU$WIN_LANDSCAPE" != 00 ]; then
  echo "--erista-gpu-display needs the 720x1280 POST buffer and owns Display A: do not combine with --erista-hayato-gpu / --win-landscape" >&2; exit 1
fi
if [ "$FAST_INIT" = 1 ] && [ "$WOA" != 1 ]; then
  echo "--fast-init requires --woa (UsbPowerAuditDxe is not in the EHCI profile)" >&2
  exit 1
fi
if [ "$HAYATO_WIFI" = 1 ] && [ "$WOA$EHCI$LITE$RUJE_UEFI$ERISTA_WIFI" != 10000 ]; then
  echo "--erista-hayato-wifi needs the default WOA build (no --ehci / --lite / --ruje-uefi / --erista-wifi)" >&2; exit 1
fi
if [ "$HAYATO_GPU" = 1 ] && [ "$WOA$EHCI$LITE$RUJE_UEFI" != 1000 ]; then
  echo "--erista-hayato-gpu needs the default WOA build (no --ehci / --lite / --ruje-uefi)" >&2; exit 1
fi
if [ "$ERISTA_WIFI" = 1 ] && { [ "$RUJE_UEFI" != 1 ] || [ "$WOA" != 1 ]; }; then
  echo "--erista-wifi requires the ruje WOA profile; use --erista-dock or combine --ruje-uefi --woa" >&2
  exit 1
fi

for t in git python3 aarch64-linux-gnu-gcc iasl make; do command -v $t >/dev/null || { echo "missing tool: $t" >&2; exit 1; }; done

for target in "$WORK" "$OUT"; do
  case "$target" in
    "$HERE/work"|"$HERE/out") ;;
    *) echo "refusing to clean unexpected path: $target" >&2; exit 1 ;;
  esac
  if [ -L "$target" ]; then
    echo "refusing to clean symlink: $target" >&2
    exit 1
  fi
done
rm -rf -- "$WORK" "$OUT"
mkdir -p "$WORK" "$OUT"
if [ "$B01" = aula ]; then
  # HEG-001: also emit DanilKhmyrov's loader (release + source + rebuild). Separate tree and toolchain; runs before edk2 202611 is set up.
  echo "== HEG-001: DanilKhmyrov/windows-switch v0.8.1 =="
  "$HERE/tools/aula/build_danil.sh"
  cp -r "$HERE/out-aula" "$OUT/official"
fi
cd "$WORK"
python3 -m venv venv >/dev/null && . venv/bin/activate     # tools use only the stdlib; venv keeps the host clean

echo "== fetch (always fresh) =="
if [ $RUJE_UEFI = 1 ]; then
  git clone -q --depth 300 https://github.com/steck0714/winx NintendoSwitchPkg
  # steck0714/winx 53fd107 (2026-12-18) already carries patches 0001-0028 and conflicts with the ruje tree (NintendoSwitch.fdf).
  # The ruje profile therefore merges the pre-patch base; patches/ are applied on top below, as before.
  git -C NintendoSwitchPkg checkout -q "${WINX_REV:-$RUJE_STECK_BASE}"
  git clone -q --depth 300 https://github.com/ruje0504-2/winx ref_ruje
else
  if [ -n "$WINX_REV" ]; then
    mkdir NintendoSwitchPkg && git -C NintendoSwitchPkg init -q && git -C NintendoSwitchPkg fetch -q --depth 1 https://github.com/steck0714/winx "$WINX_REV" && git -C NintendoSwitchPkg checkout -q FETCH_HEAD
    [ "$(git -C NintendoSwitchPkg rev-parse HEAD)" = "$WINX_REV" ] || { echo "--winx-rev must be a full 40-char commit sha" >&2; exit 1; }
  else
    git clone -q --depth 1 https://github.com/steck0714/winx NintendoSwitchPkg
  fi
  git clone -q --depth 1 https://github.com/ruje0504-2/winx ref_ruje
fi
git clone -q --depth 1 https://github.com/hayato41200/Windows-for-Switch ref_hayato
git clone -q --depth 1 https://github.com/hayato41200/Windows-for-Switch-Drivers ref_hayato_drivers
git clone -q --depth 1 --branch "$EDK2_TAG" https://github.com/tianocore/edk2 edk2
git -C edk2 submodule update --init --depth 1 -q
{ for d in NintendoSwitchPkg ref_ruje ref_hayato ref_hayato_drivers edk2; do echo "$d $(git -C $d rev-parse HEAD)"; done; } | tee "$OUT/sources.txt"
if [ $RUJE_UEFI = 1 ]; then
  echo "== NintendoSwitchPkg = ruje (hdh001-hekate-sd) + steck, merged =="
  git -C ref_ruje fetch -q ../NintendoSwitchPkg HEAD
  git -C ref_ruje -c user.name=winx-builder -c user.email=builder@invalid merge -q --no-edit FETCH_HEAD   # conflict = failure (set -e)
  { echo "merged_ruje $(git -C ref_ruje rev-parse HEAD)"; } >> "$OUT/sources.txt"
  rm -rf NintendoSwitchPkg && mkdir NintendoSwitchPkg
  git -C ref_ruje archive HEAD | tar -x -C NintendoSwitchPkg
  # keep the UEFI package only: Windows driver sources, docs, prebuilt images and release archives are not inputs
  # ...except headers that UEFI sources #include from WindowsDrivers (GPU/Wi-Fi/dock ACPI); keep *.h of each referenced dir
  ( cd NintendoSwitchPkg && mkdir -p ../keep_h && for d in $(grep -rho '#include "[./]*/WindowsDrivers/[^"]*"' Drivers AcpiTables 2>/dev/null | sed 's|#include "[./]*/||;s|"||' | xargs -r -n1 dirname | sort -u); do mkdir -p "../keep_h/$d" && cp "$d"/*.h "../keep_h/$d/"; done
    rm -rf WindowsDrivers WindowsSetup docs release archive contingency winx-display winpe bl33 bl33_fsdrv.bin bl33_xusbd.bin
    cp -r ../keep_h/. . ; rm -rf ../keep_h )
else
  rm -rf NintendoSwitchPkg/.git
fi
rm -rf NintendoSwitchPkg/.git

pin() { # dir url sha  -> fetch exactly that commit, verify
  mkdir -p "$1"; git -C "$1" init -q; git -C "$1" fetch -q --depth 1 "$2" "$3"; git -C "$1" checkout -q FETCH_HEAD
  [ "$(git -C "$1" rev-parse HEAD)" = "$3" ] || { echo "pin mismatch for $1" >&2; exit 1; }
}
if [ $FSDRV = 1 ]; then
  git clone -q --depth 1 --branch $EFIFS_TAG https://github.com/pbatard/efifs.git edk2/EfiFsPkg
  [ "$(git -C edk2/EfiFsPkg rev-parse HEAD)" = "$EFIFS_COMMIT" ] || { echo "EfiFs commit mismatch" >&2; exit 1; }
  rm -rf edk2/EfiFsPkg/grub edk2/EfiFsPkg/gnu-efi
  pin edk2/EfiFsPkg/grub    https://github.com/rhboot/grub2.git "$GRUB_SHA"
  pin edk2/EfiFsPkg/gnu-efi https://github.com/ncroxon/gnu-efi.git "$GNUEFI_SHA"
  ( cd edk2/EfiFsPkg/grub && git apply --check ../0001-GRUB-fixes.patch && git apply ../0001-GRUB-fixes.patch \
    && mkdir -p include/grub && ln -s arm64 include/grub/cpu )
fi

# steck0714/winx 53fd107 (2026-12-18) already contains patches 0001-0028. Applying them again fails on every hunk,
# so: if ALL patches reverse-apply cleanly (newest first) on a scratch copy, the fetched tree already has them.
patches_already_in_tree() {
  local t rc=0; t=$(mktemp -d); cp -a NintendoSwitchPkg/. "$t"/
  # winx 4e1a8d8 carries the bds_reconnect lines itself; take them out of the scratch copy, they sit in 0008/0013 context
  python3 -I "$HERE/tools/bds_reconnect.py" "$t" --remove >/dev/null
  ( cd "$t" && git init -q . 2>/dev/null
    for p in $(ls "$HERE"/patches/*.patch | sort -r); do
      git apply -R --check "$p" 2>/dev/null && git apply -R "$p" 2>/dev/null || exit 1
    done ) || rc=1
  rm -rf "$t"; return $rc
}

echo "== patches (conflict = failure) =="
if patches_already_in_tree; then
  if [ -n "$SKIP_PATCHES" ]; then
    echo "--skip-patch cannot work: the fetched NintendoSwitchPkg already contains all patches/*.patch (steck0714/winx 53fd107 or later)." >&2
    echo "Bisect against the old base instead: --winx-rev=2a081e25012cacfa6194238d30c089770a7bebda (pre-patch base)." >&2
    exit 1
  fi
  echo "already in upstream: patches/0001..$(ls "$HERE"/patches/*.patch | tail -1 | xargs basename | cut -c1-4) are part of the fetched NintendoSwitchPkg; not applying again"
else
for p in "$HERE"/patches/*.patch; do
  skip=0; for k in $SKIP_PATCHES; do case "$(basename "$p")" in "$k"*) skip=1 ;; esac; done
  if [ $skip = 1 ]; then echo "SKIPPED $(basename "$p")"; continue; fi
  # ruje profile: patches/ruje/<same name> replaces a patch whose context differs in the ruje tree (same change, re-based)
  q="$p"; [ $RUJE_UEFI = 1 ] && [ -f "$HERE/patches/ruje/$(basename "$p")" ] && q="$HERE/patches/ruje/$(basename "$p")"
  ( cd NintendoSwitchPkg && git init -q . 2>/dev/null; git apply --check "$q" && git apply "$q" && echo "applied $(basename "$q")$([ "$q" != "$p" ] && echo " (ruje variant)")" )
done
fi
rm -rf NintendoSwitchPkg/.git

if [ $LITE = 1 ]; then
  echo "== Switch Lite (HDH-001): card header + NTFS driver =="
  HDR=NintendoSwitchPkg/WindowsDrivers/t214/Hoag/drivers/Tegra210Sdhc/src/winarm-target.h
  mkdir -p "$(dirname "$HDR")"
  if [ -n "$LITE_TARGET" ]; then cp "$LITE_TARGET" "$HDR"
  else python3 -I "$HERE/tools/lite_target.py" unbound ref_ruje "$HDR"; fi
  NTFS=NintendoSwitchPkg/LiteSdTest/ntfs_aa64_ro.efi
  curl -fsSL --retry 3 -o "$NTFS" https://github.com/pbatard/ntfs-3g/releases/download/1.9/ntfs_aa64_ro.efi
  echo "c04d008d79b4add54a2a770fb904b0df89ae7b1ea63d2d7e5d273145f4106a45  $NTFS" | sha256sum -c - >/dev/null || { echo "ntfs_aa64_ro.efi sha256 mismatch" >&2; exit 1; }
fi

# UART-B: keep the Windows inbox UART driver off the unclocked block (Joy-Con rails use switchjoy, ACPI\SWOA0A01)
python3 -I "$HERE/tools/acpi_uart2.py" NintendoSwitchPkg

if [ $ERISTA_GPU = 1 ]; then
  echo "== Erista GPU node (SWOA0F02) =="
  python3 -I "$HERE/tools/erista-gpu/apply_gpu_patch.py" NintendoSwitchPkg/OperatingSystems/Windows/Acpi/SwitchExtensions.asl
fi

if [ $HAYATO_EXTRAS = 1 ] || [ $HAYATO_TOUCH = 1 ]; then
  echo "== hayato41200 extras =="
  H=(); [ $HAYATO_EXTRAS = 1 ] && H+=(menu); [ $HAYATO_TOUCH = 1 ] && H+=(touch)
  python3 -I "$HERE/tools/hayato_extras.py" ref_hayato NintendoSwitchPkg "${H[@]}"
fi

# hand-off only for the board bring-up profile: --ehci keeps winx's own clock/PMIC setup
if [ $WOA = 1 ] && [ $NO_HANDOFF = 0 ]; then
  python3 -I "$HERE/tools/hayato_handoff.py" NintendoSwitchPkg   # Erista: hayato41200 clock/PMIC/pinmux hand-off
fi
python3 -I "$HERE/tools/ehci_fallback_acpi.py" NintendoSwitchPkg   # EHC0 for Windows when UEFI fell back to EHCI
[ $RAM_4G = 0 ] || python3 -I "$HERE/tools/ram4g.py" NintendoSwitchPkg
python3 -I "$HERE/tools/ehci_poll.py" NintendoSwitchPkg   # bm92t36 poll: 1 s, stops when I2C is dead
[ $EHCI_IRQ = 0 ] || python3 -I "$HERE/tools/ehci_irq.py" NintendoSwitchPkg
[ $WOA = 0 ] || python3 -I "$HERE/tools/xusb_skip.py" NintendoSwitchPkg   # no XUSB firmware: go to EHCI without trying xHCI
[ $WOA = 0 ] || [ -n "$B01" ] || python3 -I "$HERE/tools/hekate_usb.py" NintendoSwitchPkg   # after xusb_skip: R412H-R414H for the xHCI path only
[ $WOA = 0 ] || [ -n "$B01" ] || [ $RUJE_UEFI = 1 ] || python3 -I "$HERE/tools/usb_vbus_boot.py" NintendoSwitchPkg   # VBUS on at boot with nothing plugged in (keyboard plugged later)
[ $WOA = 0 ] || [ -n "$B01" ] || [ $RUJE_UEFI = 1 ] || python3 -I "$HERE/tools/usb_hotplug.py" NintendoSwitchPkg   # xHCI: redo VBUS on plug/unplug, as EhciDxeTegra does
[ $WOA = 0 ] || [ -n "$B01" ] || [ $RUJE_UEFI = 1 ] || python3 -I "$HERE/tools/acpi_i2c_dep.py" NintendoSwitchPkg   # FAN0 / BAT0 start after I2C1
[ $HAYATO_WIFI = 0 ] || python3 -I "$HERE/tools/hayato_wifi.py" NintendoSwitchPkg ref_hayato   # after hayato_handoff (LDO1 / pinmux)
[ $HAYATO_GPU = 0 ] || python3 -I "$HERE/tools/hayato_display.py" NintendoSwitchPkg ref_hayato $([ $ERISTA_GPU = 0 ] || echo --display-only)
[ $WOA$VERBOSE_INIT != 10 ] || python3 -I "$HERE/tools/xhci_quiet.py" NintendoSwitchPkg   # no bring-up log drawing / periodic report
python3 -I "$HERE/tools/winx_remap.py" NintendoSwitchPkg   # Windows from \switchroot\winx\windows (0xc000000f)
python3 -I "$HERE/tools/bds_reconnect.py" NintendoSwitchPkg   # drivers connected again after board init, before the boot menu
if [ $WIN_LANDSCAPE = 1 ]; then python3 -I "$HERE/tools/win_landscape.py" NintendoSwitchPkg; fi
if [ $GPU_PROBE = 1 ]; then python3 -I "$HERE/tools/gpu_probe.py" NintendoSwitchPkg; fi
python3 -I "$HERE/tools/storage_xfer.py" NintendoSwitchPkg   # StorageXfer.efi: pick/copy files between SD/USB/HDD/SSD volumes

echo "== migrate DSC/FDF to $EDK2_TAG =="
python3 -I "$HERE/tools/prepare_xhci_tegra.py" edk2 NintendoSwitchPkg
python3 -I "$HERE/tools/xhci_wc.py" NintendoSwitchPkg   # XhciDxeTegra: write-combined DMA buffers (hayato41200)
python3 -I "$HERE/tools/migrate_edk2_202611.py" NintendoSwitchPkg edk2
python3 -I "$HERE/tools/check_refs.py" "$WORK" $([ $FSDRV = 1 ] || echo "--skip SWITCH_FSDRV")

echo "== build =="
export WORKSPACE=$WORK PACKAGES_PATH=$WORK/edk2:$WORK GCC_AARCH64_PREFIX=aarch64-linux-gnu-
[ $BOOT_LOG = 0 ] || [ -n "$B01" ] || python3 -I "$HERE/tools/boot_log.py" NintendoSwitchPkg   # after the other UsbPowerAudit.c changes
ARGS=(-D SWITCH_HEKATE=1 -D SWITCH_BIGFD=1 -D SWITCH_FB_ROTATE=2 -D SWITCH_ACPI_SD_NVTSDHC=1)
if [ $LITE = 1 ]; then
  # same flag set as docs/hdh001-home/README.md "Compile the Lite profile" (ruje0504-2/winx)
  ARGS=(-D SWITCH_HEKATE=1 -D SWITCH_FB_ROTATE=2 -D SWITCH_EXCFB=1 -D SWITCH_ACPI_SD_NVTSDHC=1 -D SWITCH_LITE_TOUCH=1
        -D SWITCH_LITE_POWER=1 -D SWITCH_LITE_FAN=1 -D SWITCH_FAN_DUTY=76 -D SWITCH_LITE_RESET=1 -D SWITCH_LITE_PERFORMANCE=1
        -D SWITCH_LITE_SYSTEM=1 -D SWITCH_LITE_AUDIO=1 -D SWITCH_LITE_BLUETOOTH=1 -D SWITCH_LITE_BACKLIGHT=1
        -D SWITCH_LITE_BOOT_SD=1 -D SWITCH_WIFI_RUNTIME=1 -D SWITCH_LITE_XUSB=1 -D SWITCH_LITE_SIO=1)
elif [ -n "$B01" ]; then
  [ "$B01" = iowa ] && ARGS+=(-D SWITCH_BOARD_MARIKO=1)
  [ "$B01" = aula ] && ARGS+=(-D SWITCH_BOARD_OLED=1)
elif [ $WOA = 1 ]; then
  ARGS+=(-D SWITCH_WOA=1 -D SWITCH_ACPI_XHCI=1 -D SWITCH_ACPI_EHCI=1) # xHCI stack (XUSB firmware from the ESP), EHCI fallback
else
  # --ehci: SWOA devices are NOT described. Nothing powers or clocks them in this profile and a Windows driver
  # that touches a gated block stalls the CPU (boot freezes under the spinner).
  ARGS+=(-D SWITCH_USB=1 -D SWITCH_ACPI_EHCI=1) # EHCI stack: EhciDxeTegra, no xHCI
fi
[ $FSDRV = 1 ] && ARGS+=(-D SWITCH_FSDRV=1)
[ $FAST_INIT = 1 ] && ARGS+=(-D SWITCH_FAST_INIT=1)
[ $SD_FAST = 1 ] && ARGS+=(-D SWITCH_SD_FAST=1)
{ [ $HAYATO_EXTRAS = 1 ] || [ $HAYATO_TOUCH = 1 ]; } && ARGS+=(-D SWITCH_HAYATO_EXTRAS=1)
[ $HAYATO_TOUCH = 1 ] && ARGS+=(-D SWITCH_HAYATO_TOUCH=1)
[ $GPU_PROBE = 1 ] && ARGS+=(-D SWITCH_GPU_PROBE=1)
[ $ERISTA_BOARD = 1 ] && ARGS+=(-D SWITCH_BOARD_ERISTA=1)
[ $ERISTA_DOCK = 1 ] && ARGS+=(-D SWITCH_ERISTA_DISPLAY=1 -D SWITCH_DOCK_DISPLAY=1)
# --erista-dock already passes SWITCH_ERISTA_DISPLAY
[ "$ERISTA_PANEL$ERISTA_DOCK" = 10 ] && ARGS+=(-D SWITCH_ERISTA_DISPLAY=1)
[ $ERISTA_WIFI = 1 ] && ARGS+=(-D SWITCH_WIFI_ERISTA=1)
[ $JOYCON = 1 ] && ARGS+=(-D SWITCH_JOYCON=1 -D SWITCH_FAN_DUTY=76)
[ $ERISTA_GPU = 1 ] && ARGS+=(-D SWITCH_ERISTA_GPU=1)   # GPU0 includes the LIC window: TegraGpu cannot start without it (interrupt path untested on Erista)
cd edk2; set +u; set --; . edksetup.sh >/dev/null; set -u   # `set --`: a sourced script inherits our options (--woa ...) and edksetup.sh rejects them
make -C BaseTools -j"$(nproc)" >/dev/null
build -a AARCH64 -p NintendoSwitchPkg/NintendoSwitch.dsc -t GCC -b RELEASE "${ARGS[@]}" -n "$(nproc)" | tee "$OUT/build.log" | tail -3
FV=$WORK/Build/NintendoSwitch-AARCH64/RELEASE_GCC/FV
[ $GPU_PROBE = 1 ] && cp "$WORK/Build/NintendoSwitch-AARCH64/RELEASE_GCC/AARCH64/GpuProbeApp.efi" "$OUT/GpuProbe.efi"
[ $GPU_PROBE = 1 ] && cp "$WORK/Build/NintendoSwitch-AARCH64/RELEASE_GCC/AARCH64/XusbProbeApp.efi" "$OUT/XusbProbe.efi"
cp "$WORK/Build/NintendoSwitch-AARCH64/RELEASE_GCC/AARCH64/WinxRemapDxe.efi" "$OUT/WinxRemapDxe.efi"
cp "$WORK/Build/NintendoSwitch-AARCH64/RELEASE_GCC/AARCH64/StorageXferApp.efi" "$OUT/StorageXfer.efi"
[ $WOA = 1 ] && cp "$WORK/Build/NintendoSwitch-AARCH64/RELEASE_GCC/AARCH64/XhciDxeTegra.efi" "$OUT/XhciDxeTegra.efi"
cd "$WORK"

echo "== bl33.bin =="
python3 -I NintendoSwitchPkg/Tools/make-bl33.py --fd "$FV/TEGRA210_EFI.fd" --map "$FV/FVMAIN_COMPACT.Fv.map" -o "$OUT/bl33.bin"
python3 -I NintendoSwitchPkg/Tools/make-bl33.py --verify "$OUT/bl33.bin" --map "$FV/FVMAIN_COMPACT.Fv.map"
python3 -I - "$OUT/bl33.bin" <<'PY'
import sys
d=open(sys.argv[1],'rb').read()
if bytes.fromhex('3e6a0f5a4c2d1b4c9e517b3f168a0c42') in d: sys.exit('XUSB firmware GUID found in image (must not be embedded)')
print('xusb firmware absent: ok')
PY
( cd "$OUT" && sha256sum bl33.bin | tee bl33.bin.sha256 )
if [ $LITE = 1 ]; then bash "$HERE/tools/lite_1m.sh" "${ARGS[@]}"; fi   # Lite: bl33.bin (original size) + bl33-1.bin (1 MiB)
if [ $LITE = 1 ] && [ $LITE_UNBOUND = 1 ]; then   # same file name as a real image, so the warning file is the marker
  echo "COMPILE CHECK ONLY: out/bl33.bin and out/bl33-1.bin (Lite, unbound) has a placeholder card header and matches no SD card. Do not flash it." | tee "$OUT/DO-NOT-FLASH.txt"
fi
if [ -n "$B01" ]; then
  echo "COMPILE CHECK ONLY: out/bl33.bin was built with the --$B01 board profile. It has never run on a console. Do not flash it." | tee "$OUT/DO-NOT-FLASH.txt"
  [ "$B01" != aula ] || echo "For the Switch OLED use out/official/release-v0.8.1/wp11/bl33.bin instead (upstream release, not this out/bl33.bin)." | tee -a "$OUT/DO-NOT-FLASH.txt"
fi
# manual WinPE installer kit (unchanged upstream-style files; nothing installs automatically)
cp -r "$HERE/extras" "$OUT/winpe-installer"
echo "done: $(ls "$OUT"/bl33*.bin | head -1)  (+ $OUT/winpe-installer)"
