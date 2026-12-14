#!/usr/bin/env bash
# Renders every page and state into docs/screenshots/ using MW_UI_DEMO_STATE.
# Needs a running X display (CUI opens a real window for one frame count).
#
#   scripts/ui_shots.sh [build-dir]      (default: <repo>/build)
#
# The states are the ones demo.c knows; add a new one in both places.
# 180 frames lets the sidebar's gliding highlight settle; a shorter run caught
# it mid-glide in the unreachable state.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
build=${1:-$root/build}
bin=$build/maskwright
out=$root/docs/screenshots

if [ ! -x "$bin" ]; then
    echo "missing $bin, build first: cmake --build $build -j" >&2
    exit 1
fi
if [ -z "${DISPLAY:-}" ]; then
    echo "DISPLAY is not set; CUI needs an X display to render" >&2
    exit 1
fi

mkdir -p "$out"

states=(
    dashboard-unreachable
    dashboard-inactive
    dashboard-protected
    dashboard-protected-light
    dashboard-paused
    dashboard-blocked-ip
    dashboard-blocked-no-connection
    eventlog
    eventlog-empty
    settings
    settings-dns
    settings-unsaved
    settings-network
    settings-network-unsaved
    settings-appearance
    settings-unreachable
    profiles
    profiles-empty
    profiles-unsaved
)

for state in "${states[@]}"; do
    MW_UI_DEMO_STATE=$state \
        CUI_SCREENSHOT=$out/$state.png \
        CUI_SCREENSHOT_FRAMES=180 \
        "$bin"
    if [ ! -s "$out/$state.png" ]; then
        echo "no screenshot produced for $state" >&2
        exit 1
    fi
    echo "docs/screenshots/$state.png"
done
