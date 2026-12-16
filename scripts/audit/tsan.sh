#!/usr/bin/env bash
# TSan data-race run of the whole test suite (TestPhase.md §2.2).
set -euo pipefail
# shellcheck source=common.sh
. "$(dirname "$0")/common.sh"

command -v clang >/dev/null || { echo "clang not installed" >&2; exit 1; }
dir=$builds/tsan
audit_configure tsan -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_COMPILER=clang \
    -DMW_SANITIZER=thread
audit_build "$dir"
# BUG-001 regression: a Debug TSan build must link TSan and not ASan.
syms=$(nm "$dir/tests/test_mem")
case $syms in
    *__tsan_init*) ;;
    *) echo "tsan: TSan runtime not linked"; exit 1 ;;
esac
case $syms in
    *__asan_init*) echo "tsan: ASan linked into the TSan build"; exit 1 ;;
esac
out=$(audit_ctest "$dir" || true)
audit_summary tsan "$out" || { printf '%s\n' "$out" | tail -60; exit 1; }
