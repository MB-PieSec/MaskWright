#!/usr/bin/env bash
# Static analysis: cppcheck and clang-tidy over src/ (TestPhase.md §2.1).
# Usage: scripts/audit/static.sh [cppcheck] [clang-tidy]   (default: both)
set -euo pipefail
# shellcheck source=common.sh
. "$(dirname "$0")/common.sh"

steps=("$@")
[ ${#steps[@]} -eq 0 ] && steps=(cppcheck clang-tidy)
audit_configure static -DCMAKE_BUILD_TYPE=Debug -DMW_SANITIZER=none
dir=$builds/static

inc=(-I"$root/include" -I"$dir/include" -I"$root/tests")
[ -n "$cui_src" ] && inc+=(-I"$cui_src/include")

for step in "${steps[@]}"; do
    case $step in
    cppcheck)
        command -v cppcheck >/dev/null || { echo "cppcheck not installed" >&2; exit 1; }
        cppcheck -j"$jobs" --enable=warning,style,performance,portability \
            --std=c99 --language=c --inline-suppr \
            --suppress=missingIncludeSystem \
            --output-file="$dir/cppcheck.txt" \
            "${inc[@]}" "$root/src" "$root/tests" "$root/include" \
            >/dev/null 2>&1 || true
        n=$(grep -cE "^[^ ].*: (error|warning|style|performance|portability):" \
            "$dir/cppcheck.txt" || true)
        echo "summary (cppcheck): $n findings, list $dir/cppcheck.txt"
        ;;
    clang-tidy)
        command -v clang-tidy >/dev/null || { echo "clang-tidy not installed" >&2; exit 1; }
        : >"$dir/clang-tidy.txt"
        find "$root/src" -name '*.c' | sort | xargs -P "$jobs" -I{} \
            clang-tidy -p "$dir" --quiet --extra-arg=-Wno-unknown-pragmas {} \
            >>"$dir/clang-tidy.txt" 2>&1 || true
        n=$(grep -cE "(warning|error):" "$dir/clang-tidy.txt" || true)
        echo "summary (clang-tidy): $n findings, list $dir/clang-tidy.txt"
        ;;
    *) echo "unknown step: $step (use cppcheck or clang-tidy)" >&2; exit 2 ;;
    esac
done
