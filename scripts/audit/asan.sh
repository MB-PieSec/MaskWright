#!/usr/bin/env bash
# ASan + UBSan run of the whole test suite (TestPhase.md §2.2).
# Usage: scripts/audit/asan.sh [gcc|clang ...]   (default: gcc clang)
set -euo pipefail
# shellcheck source=common.sh
. "$(dirname "$0")/common.sh"

ccs=("$@")
[ ${#ccs[@]} -eq 0 ] && ccs=(gcc clang)
status=0
for cc in "${ccs[@]}"; do
    command -v "$cc" >/dev/null || { echo "$cc not installed" >&2; exit 1; }
    echo "== asan ($cc)"
    audit_configure "asan-$cc" -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_COMPILER="$cc"
    audit_build "$builds/asan-$cc"
    out=$(audit_ctest "$builds/asan-$cc" || true)
    audit_summary "asan $cc" "$out" ||
        { status=1; printf '%s\n' "$out" | tail -40; }
done
exit $status
