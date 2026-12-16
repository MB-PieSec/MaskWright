#!/usr/bin/env bash
# Read-only scan for leftovers from the old product name. Changes nothing.
# Lists what it finds; cleanup is a separate, manual owner procedure
# (docs/LEFTOVER_CLEANUP.md).
set -u
shopt -s nullglob

OLD=maskwright
FOUND=0
declare -A SEEN

section() {
    printf '\n== %s ==\n' "$1"
}

report() {
    printf '  FOUND %s\n' "$1"
    FOUND=$((FOUND + 1))
}

add() { # path
    local p=$1
    [ -e "$p" ] || [ -L "$p" ] || return 0
    [ -n "${SEEN[$p]+x}" ] && return 0
    SEEN[$p]=1
    report "$p"
}

check_paths() { # section, paths...
    local name=$1 before=$FOUND p
    shift
    section "$name"
    for p in "$@"; do add "$p"; done
    [ "$FOUND" -eq "$before" ] && echo "  none"
}

paths=(
    /etc/systemd/system/"$OLD".service
    /etc/systemd/system/"$OLD".service.d
    /etc/systemd/system/"$OLD"-*.service
    /etc/systemd/system/*.wants/"$OLD".service
    /usr/lib/systemd/system/"$OLD".service
    /usr/lib/systemd/system/"$OLD"-*.service
    /lib/systemd/system/"$OLD".service
    /run/systemd/system/"$OLD".service
)
check_paths "systemd units and drop-ins" "${paths[@]}"

section "nftables tables"
if ! command -v nft >/dev/null 2>&1; then
    echo "  SKIP nft not installed"
elif ! tables=$(nft list tables 2>&1); then
    echo "  UNREADABLE (run with privileges to inspect firewall leftovers)"
else
    before=$FOUND
    while IFS= read -r line; do
        [ -n "$line" ] || continue
        report "nftables: $line"
    done <<<"$(printf '%s\n' "$tables" | grep -w "$OLD" || true)"
    [ "$FOUND" -eq "$before" ] && echo "  none"
fi

section "cgroups"
if [ -d /sys/fs/cgroup ]; then
    before=$FOUND
    for p in /sys/fs/cgroup/"$OLD"-run /sys/fs/cgroup/"$OLD" \
        /sys/fs/cgroup/"$OLD"*; do
        add "$p"
    done
    [ "$FOUND" -eq "$before" ] && echo "  none"
else
    echo "  SKIP /sys/fs/cgroup not mounted"
fi

paths=(
    /var/lib/"$OLD"
    /var/log/"$OLD"
    /run/"$OLD"
    /etc/"$OLD"
    /usr/share/"$OLD"
    /usr/share/doc/"$OLD"
    /usr/libexec/"$OLD"*
    /usr/local/bin/"$OLD"*
    /usr/local/sbin/"$OLD"*
    /usr/bin/"$OLD"*
    /usr/sbin/"$OLD"*
)
check_paths "data, runtime, config, docs and binaries" "${paths[@]}"

paths=(
    /etc/resolv.conf."$OLD"-backup
    /etc/NetworkManager/conf.d/90-"$OLD"-dns.conf
    /etc/NetworkManager/conf.d/90-"$OLD"-dns.conf."$OLD"-backup
    /etc/NetworkManager/conf.d/*."$OLD"-backup
)
check_paths "resolv.conf and DNS takeover leftovers" "${paths[@]}"

section "saved original-timezone records"
before=$FOUND
if [ -f /var/lib/"$OLD"/settings.conf ]; then
    tz=$(grep -m1 '^tz_original=' /var/lib/"$OLD"/settings.conf 2>/dev/null || true)
    if [ -n "$tz" ]; then
        report "/var/lib/$OLD/settings.conf: $tz"
    fi
fi
[ "$FOUND" -eq "$before" ] && echo "  none"

homes=("${HOME:-}")
if [ -n "${SUDO_USER:-}" ]; then
    sudo_home=$(getent passwd "$SUDO_USER" 2>/dev/null | cut -d: -f6 || true)
    [ -n "$sudo_home" ] && homes+=("$sudo_home")
fi
paths=()
for h in "${homes[@]}"; do
    [ -n "$h" ] || continue
    paths+=(
        "$h/.mozilla/native-messaging-hosts/$OLD"*.json
        "$h/.config/chromium/NativeMessagingHosts/$OLD"*.json
        "$h/.config/google-chrome/NativeMessagingHosts/$OLD"*.json
        "$h/.config/BraveSoftware/Brave-Browser/NativeMessagingHosts/$OLD"*.json
    )
done
paths+=(
    /usr/lib/mozilla/native-messaging-hosts/"$OLD"*.json
    /usr/lib/chromium/native-messaging-hosts/"$OLD"*.json
    /etc/opt/chrome/native-messaging-hosts/"$OLD"*.json
    /etc/chromium/native-messaging-hosts/"$OLD"*.json
)
check_paths "old browser native-messaging manifests" "${paths[@]}"

printf '\n== summary ==\n'
if [ "$FOUND" -eq 0 ]; then
    echo "no old-name ($OLD) artifacts found"
else
    echo "$FOUND old-name ($OLD) artifact(s) found; see docs/LEFTOVER_CLEANUP.md before cleaning"
fi
exit 0
