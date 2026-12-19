#!/usr/bin/env bash
# BUG-046 namespace regression: loads generated rulesets with real nft inside a
# private user+net namespace and checks first-match packet acceptance for pins,
# LAN exceptions and DNS-takeover interaction.
# Refuses to run without MW_ALLOW_INTEGRATION=1 (AGENTS.md §12).
set -u

strict_skip() {
    echo "SKIP: $*" >&2
    if [ "${MW_STRICT_SKIPS:-0}" = "1" ]; then
        echo "FAIL: strict mode treats skip as failure: $*" >&2
        exit 1
    fi
    exit 77
}

if [ "${MW_ALLOW_INTEGRATION:-}" != "1" ]; then
    strict_skip "MW_ALLOW_INTEGRATION=1 is not set (creates nftables rules inside a private network namespace)"
fi

if [ "${1:-}" != "--inside" ]; then
    ctl=${1:-}
    [ -x "$ctl" ] || {
        echo "missing executable '$ctl'; pass steadipiectl path" >&2
        exit 1
    }
    for tool in unshare nft ip python3; do
        if ! command -v "$tool" >/dev/null 2>&1; then
            strict_skip "need $tool"
        fi
    done
    if ! unshare --user --map-root-user --net true >/dev/null 2>&1; then
        strict_skip "user/net namespace unavailable"
    fi
    exec unshare --user --map-root-user --net bash "$0" --inside "$ctl"
fi
shift

if [ "$#" -ne 1 ]; then
    echo "usage: firewall_order.sh --inside /path/to/steadipiectl" >&2
    exit 2
fi
ctl=$1
[ -x "$ctl" ] || {
    echo "missing executable '$ctl'" >&2
    exit 1
}
slug=$(basename "$ctl")
slug=${slug%ctl}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/fw-order-XXXXXX") || exit 1
iface=mwtest0
cleanup() {
    nft delete table inet "$slug" 2>/dev/null || true
    ip link del "$iface" 2>/dev/null || true
    rm -rf "$tmp"
}
trap cleanup EXIT
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 143' TERM

if ! nft list tables >/dev/null 2>&1; then
    strict_skip "nft is not permitted in this namespace"
fi

ip link add "$iface" type dummy || exit 1
ip link set "$iface" up || exit 1
ip -6 addr add 2001:db8::1/64 dev "$iface" || exit 1
ip -6 addr add fc00::1/64 dev "$iface" || exit 1
ip addr add 10.10.0.1/24 dev "$iface" || exit 1

"$ctl" fw dry-run --pin '[2001:db8::2]:443' --allow-lan > "$tmp/ipv6.rules" || exit 1
nft -c -f "$tmp/ipv6.rules" || exit 1
nft -f "$tmp/ipv6.rules" || exit 1
python3 - <<'PY' || exit 1
import errno, socket, sys
cases = [
    ("2001:db8::2", 443, socket.AF_INET6, False),
    ("fc00::2", 443, socket.AF_INET6, False),
    ("2001:db8::3", 444, socket.AF_INET6, True),
]
bad = 0
for host, port, fam, expect_drop in cases:
    s = socket.socket(fam, socket.SOCK_DGRAM)
    try:
        s.sendto(b"x", (host, port))
        dropped = False
    except OSError as e:
        dropped = e.errno in (errno.EACCES, errno.EPERM)
        if e.errno not in (errno.EACCES, errno.EPERM, errno.ECONNREFUSED,
                           errno.ENETUNREACH, errno.EHOSTUNREACH,
                           errno.EADDRNOTAVAIL):
            print("unexpected errno", host, e)
            bad += 1
    finally:
        s.close()
    print(f"{host}:{port} dropped={int(dropped)} expect_drop={int(expect_drop)}")
    if dropped != expect_drop:
        bad += 1
sys.exit(1 if bad else 0)
PY

nft delete table inet "$slug" || exit 1
"$ctl" fw dry-run --dns-takeover --pin '10.10.0.2:53' > "$tmp/dns.rules" || exit 1
nft -c -f "$tmp/dns.rules" || exit 1
nft -f "$tmp/dns.rules" || exit 1
python3 - <<'PY' || exit 1
import errno, socket, sys
cases = [
    ("10.10.0.2", 53, False),
    ("10.10.0.3", 53, True),
]
bad = 0
for host, port, expect_drop in cases:
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.sendto(b"x", (host, port))
        dropped = False
    except OSError as e:
        dropped = e.errno in (errno.EACCES, errno.EPERM)
        if e.errno not in (errno.EACCES, errno.EPERM, errno.ECONNREFUSED,
                           errno.ENETUNREACH, errno.EHOSTUNREACH,
                           errno.EADDRNOTAVAIL):
            print("unexpected errno", host, e)
            bad += 1
    finally:
        s.close()
    print(f"{host}:{port} dropped={int(dropped)} expect_drop={int(expect_drop)}")
    if dropped != expect_drop:
        bad += 1
sys.exit(1 if bad else 0)
PY

echo "RESULT pass=2 fail=0 skip=0"
echo "SUMMARY integration_firewall_order: run=2 passed=2 failed=0 skipped=0"
echo "firewall_order: ordering scenarios passed"
exit 0
