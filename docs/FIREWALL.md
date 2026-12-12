# Firewall (nftables)

Status: the backend and the manual commands exist. The daemon does not use them
yet (M3.4) and nothing is installed at boot (M3.5).

## What it touches

One dedicated table only: `inet <product slug>` (today `inet maskwright`). Every
apply writes the complete ruleset to a private temp file (`0600`, removed right
after) and hands it to `nft -f`, which applies it as one transaction. Tables we
did not create are never flushed, edited, or deleted. The public API refuses an
empty ruleset, so a bug cannot silently unblock everything.

`disarm` is the same mechanism with the smallest ruleset that removes our
table, so it is safe to run when nothing is applied.

## The ruleset

`maskwrightctl fw dry-run` prints it without running anything:

```
# maskwright: generated kill-switch ruleset; replaced as a whole, do not edit
table inet maskwright { }
delete table inet maskwright
table inet maskwright {
    chain output {
        type filter hook output priority 0; policy drop;
        oifname "lo" accept
        ip daddr 203.0.113.9 tcp dport 51820 accept
        ip daddr 203.0.113.9 udp dport 51820 accept
        ip daddr { 10.0.0.0/8, 172.16.0.0/12, 192.168.0.0/16 } accept
        ip6 daddr { fc00::/7, fe80::/10 } accept
    }
}
```

- Only **output** is filtered. Egress is where identity leaks happen; inbound
  filtering is not part of this ruleset.
- Loopback is always allowed.
- `--pin IP:PORT` allows tcp and udp to that literal address and port (covers
  WireGuard and OpenVPN). Hostnames are rejected: resolving DNS to find the
  kill-switch exception would defeat it.
- `--allow-lan` allows the usual private IPv4 ranges and IPv6 ULA/link-local.
- The first three lines replace our table as a whole: create-if-missing, delete,
  recreate. Repeating an apply cannot stack rules.

## Commands

`fw dry-run` needs neither root nor nft. `fw status` needs root because it asks
nft. `apply` and `disarm` need root.

```
maskwrightctl fw dry-run [--pin IP:PORT]... [--allow-lan]
maskwrightctl fw apply --dev-revert-after=SEC [--pin IP:PORT]... [--allow-lan]
maskwrightctl fw status
maskwrightctl disarm
```

`fw apply` **requires** `--dev-revert-after` (1..3600 seconds). The revert is a
detached child, so it still fires if the CLI is killed or its terminal closes.
On a terminal you may type `keep` to cancel the revert and retain the rules;
remove them later with `disarm`. Ctrl-C kills only the CLI; the timer still
removes the rules.

`maskwrightctl disarm` never talks to the daemon, so it works when the daemon is
dead or was never started. It is the emergency recovery command.

## Testing policy

Never test firewall changes on the host without the revert timer. Prefer a
throwaway network namespace:

```
unshare -rmn bash
ip link set lo up
# ... run apply/disarm here; nothing outside the namespace changes
```

The backend executes the system `nft` binary found through `PATH`. The daemon's
systemd unit (M3.5) must pin a `PATH` that includes `/usr/sbin`.

## Known limits

- No daemon integration and no boot persistence yet: a reboot clears the table,
  and the daemon cannot arm it (M3.4, M3.5).
- `fw status` reads `nft list table`'s exit status. If nft fails for another
  reason it reads as "not armed"; this will be tightened with persistence.
- Pins are limited to four, and the protocol is not selectable (tcp and udp are
  both allowed on the pinned port).
- Traffic behaviour was checked in a two-namespace test, not on a host; the
  repeatable version is M3.6.
