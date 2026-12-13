#!/bin/sh
# Opening the DNS listener before the log is deliberate, but a later startup
# failure must release it rather than leak its heap state.
set -eu

daemon=$1
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

if "$daemon" --socket "$tmp/socket" --log "$tmp/missing/events.log" \
    --dns-listen 127.0.0.1:0 \
    --dns-doh https://resolver.test/dns-query >"$tmp/output" 2>&1; then
    echo "daemon unexpectedly started with an unavailable log path" >&2
    exit 1
fi

grep -q 'cannot open log' "$tmp/output" || {
    cat "$tmp/output" >&2
    echo "daemon failed before reaching the log-open check" >&2
    exit 1
}
if grep -q 'LeakSanitizer: detected memory leaks' "$tmp/output"; then
    cat "$tmp/output" >&2
    exit 1
fi
