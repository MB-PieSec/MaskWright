# shellcheck shell=bash
# Shared helpers for scripts/audit/*.sh (sourced, not run directly).
#
# Builds live in build-audit/ (gitignored) and reuse the CUI source an existing
# build already fetched into _deps, so every script works offline.
# Override the build root with MW_AUDIT_BUILD_DIR, jobs with MW_AUDIT_JOBS.

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
builds=${MW_AUDIT_BUILD_DIR:-$root/build-audit}
jobs=${MW_AUDIT_JOBS:-$(nproc 2>/dev/null || echo 4)}

cui_src=
for d in "$root"/build*/_deps/cui-src; do
    if [ -d "$d" ]; then cui_src=$d; break; fi
done

audit_configure() { # <name> [cmake args...]; result dir in $dir
    local name=$1; shift
    dir=$builds/$name
    local args=(-S "$root" -B "$dir" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON)
    [ -n "$cui_src" ] && args+=(-DFETCHCONTENT_SOURCE_DIR_CUI="$cui_src")
    cmake "${args[@]}" "$@" >/dev/null
}

audit_build() { # <dir>
    cmake --build "$1" -j"$jobs" >"$1/build.log" 2>&1 || {
        echo "build failed ($1), last lines:"
        tail -20 "$1/build.log"
        return 1
    }
}

audit_ctest() { # <dir> [ctest args...]
    local d=$1; shift
    ctest --test-dir "$d" --output-on-failure "$@" 2>&1
}

audit_summary() { # <label> <ctest output>; returns 1 if any test failed
    local label=$1 out=$2 passed skipped failed total
    passed=$(printf '%s\n' "$out" | grep -c " Passed " || true)
    skipped=$(printf '%s\n' "$out" | grep -c '\*\*\*Skipped' || true)
    failed=$(printf '%s\n' "$out" | grep -cE '\*\*\*(Failed|Exception|Timeout)' || true)
    total=$((passed + skipped + failed))
    echo "summary ($label): $total tests, $passed passed, $skipped skipped, $failed failed"
    [ "$failed" -eq 0 ]
}
