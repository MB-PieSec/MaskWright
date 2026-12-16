#!/usr/bin/env bash
# Line coverage of the test suite over src/ using gcov via lcov.
set -euo pipefail
# shellcheck source=common.sh
. "$(dirname "$0")/common.sh"

command -v lcov >/dev/null || { echo "lcov not installed" >&2; exit 1; }
dir=$builds/coverage
audit_configure coverage -DCMAKE_BUILD_TYPE=Debug -DMW_SANITIZER=none \
    -DCMAKE_C_FLAGS="--coverage -O0" \
    -DCMAKE_EXE_LINKER_FLAGS="--coverage"
audit_build "$dir"
out=$(audit_ctest "$dir" || true)
audit_summary coverage "$out" || { printf '%s\n' "$out" | tail -40; exit 1; }

lcov --capture --directory "$dir" --output-file "$dir/all.info" \
    --quiet --ignore-errors mismatch,gcov,source,negative
lcov --extract "$dir/all.info" "$root/src/*" --output-file "$dir/src.info" \
    --quiet --ignore-errors mismatch,empty
lcov --summary "$dir/src.info" 2>&1 | grep -E "lines|functions" | sed 's/^ *//'
echo "report: $dir/src.info (html: genhtml $dir/src.info -o $dir/html)"
