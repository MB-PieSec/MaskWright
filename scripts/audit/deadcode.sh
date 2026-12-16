#!/usr/bin/env bash
# Dead-code candidates: linker --gc-sections report and cppcheck unusedFunction
# (TestPhase.md §5.3; the full evidence list is task E1).
set -euo pipefail
# shellcheck source=common.sh
. "$(dirname "$0")/common.sh"

command -v cppcheck >/dev/null || { echo "cppcheck not installed" >&2; exit 1; }
dir=$builds/deadcode
audit_configure deadcode -DCMAKE_BUILD_TYPE=Debug -DMW_SANITIZER=none \
    -DCMAKE_C_FLAGS="-ffunction-sections -fdata-sections" \
    -DCMAKE_EXE_LINKER_FLAGS="-Wl,--gc-sections -Wl,--print-gc-sections"
# Clean-first so every binary relinks and the linker report is complete.
cmake --build "$dir" --clean-first -j"$jobs" >"$dir/build.log" 2>&1 || {
    tail -20 "$dir/build.log"
    exit 1
}
# Note: --gc-sections only reports sections inside objects the linker pulled
# from the static libraries; archive members that are never referenced are not
# listed at all. cppcheck's unusedFunction pass below covers those.
grep -oE "removing unused section '[^']+'" "$dir/build.log" |
    sed -E "s/.*'\.(text|rodata|data)\.([^']+)'.*/\2/" | sort -u >"$dir/gc-sections.txt" || true

inc=(-I"$root/include" -I"$dir/include" -I"$root/tests")
[ -n "$cui_src" ] && inc+=(-I"$cui_src/include")
# Single-threaded on purpose: cppcheck 2.13 -j drops almost all unusedFunction
# results (37 found without -j, 1 with -j4 on src/).
cppcheck --enable=unusedFunction --std=c99 --language=c \
    --suppress=missingIncludeSystem --output-file="$dir/unused.txt" \
    "${inc[@]}" "$root/src" "$root/tests" "$root/include" \
    >/dev/null 2>&1 || true

echo "summary (deadcode): $(wc -l <"$dir/gc-sections.txt") linker-discarded symbols ($dir/gc-sections.txt), $(grep -c 'unusedFunction' "$dir/unused.txt" || true) cppcheck unusedFunction hits ($dir/unused.txt)"
