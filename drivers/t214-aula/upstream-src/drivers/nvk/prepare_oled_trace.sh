#!/bin/bash
# Apply Tsunami714a's opt-in step.log fix to the separate OLED Mesa checkout.
# The upstream Mesa tree without trace_compat.c does not need this local patch.
set -euo pipefail
MESA="$(cd "$1" && pwd)"
HERE="$(cd "$(dirname "$0")" && pwd)"
PATCH="$HERE/oled-step-log-opt-in.patch"
if [ ! -f "$MESA/tegra-x1-wddm/windows/trace_compat.c" ]; then
    echo "No OLED file tracer in this Mesa tree; no step.log patch is needed."
    exit 0
fi
if git -C "$MESA" apply --reverse --check "$PATCH" >/dev/null 2>&1; then
    echo "OLED step.log opt-in fix is already present."
elif git -C "$MESA" apply --check "$PATCH"; then
    git -C "$MESA" apply "$PATCH"
    echo "Applied Tsunami714a's OLED step.log opt-in fix."
else
    echo "OLED tracing source differs; review the patch against this checkout." >&2
    exit 1
fi
