#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# Installs what w4t_getwim.py / w4t_winsetup.py need on L4T Ubuntu and builds fwfetch for this machine.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd -P)
sudo apt-get update
sudo apt-get install -y wimtools ntfs-3g python3-hivex aria2 cabextract chntpw genisoimage p7zip-full curl build-essential
# fwfetch needs Rust 1.85 or newer (the Ubuntu package is often older)
have=$(cargo --version 2>/dev/null | awk '{print $2}' || true)
if [ -z "$have" ] || [ "$(printf '1.85.0\n%s\n' "$have" | sort -V | head -1)" != "1.85.0" ]; then
  echo
  echo "Rust 1.85+ is needed to build fwfetch. Install it with rustup (https://rustup.rs),"
  echo "open a new terminal and run this script again. Everything else is installed."
  exit 2
fi
cargo build --release --locked --manifest-path "$HERE/../fwfetch/Cargo.toml" --target-dir "$HOME/.cache/w4t-fwfetch"
echo "fwfetch: $HOME/.cache/w4t-fwfetch/release/fwfetch"
