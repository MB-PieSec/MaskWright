# DNS

Status: the daemon has a local forwarder (M4.1) and can point `/etc/resolv.conf`
at it (M4.2a). systemd-resolved and NetworkManager integration, leak rules and
encrypted upstreams are M4.2b, M4.2c, M4.3 and M4.5. Nothing is pointed at the
listener unless you ask for it with `--dns-takeover`.

## What runs today

```
maskwright-daemon --dns-listen 127.0.0.1:53 --dns-upstream 203.0.113.9:53
```

- Plain DNS over **UDP only**, one upstream, no cache, no recursion of its own.
  Queries are forwarded byte for byte, so EDNS, DNSSEC records, and every record
  type behave exactly as the upstream says. TCP (needed for answers over 4096
  bytes and for some resolvers) is not handled yet; clients that fall back to
  TCP will fail until M4.3.
- Both arguments are **literal addresses** (`1.2.3.4:53`, `[2001:db8::1]:53`).
  Hostnames are rejected: the forwarder must not need DNS to find its upstream,
  or a kill switch block could never be resolved.
- Port **53 needs root** (the systemd unit already has
  `CAP_NET_BIND_SERVICE`). Use a high port for development. Binding to anything
  other than loopback makes an **open resolver** that strangers can use for
  reflection attacks; only do that on a machine you control.
- A query must be a standard query with at least one question. Responses (the
  QR bit), other opcodes, short packets and datagrams over 4096 bytes are
  dropped rather than forwarded, so the listener cannot be used as a reflector.
- The reply must come from the upstream address (`connect()` on the UDP socket)
  and carry the client's transaction ID. Anything else is discarded.
- The upstream socket carries the kill-switch mark (`MW_FW_MARK`), so forwarding
  keeps working while the firewall holds everything else. Clients talk to the
  listener over loopback, which is always allowed.
- **Nothing is logged per query.** Browsing hostnames must never reach the event
  log; only the startup line, upstream failures, and the shutdown line appear.

## Pointing the system at it (M4.2a)

```
maskwright-daemon --dns-listen 127.0.0.1:53 --dns-upstream 203.0.113.9:53 \
    --dns-takeover
```

- **Opt in explicitly.** Without `--dns-takeover` the file is never touched.
- The listen address must be **one address on port 53**: `resolv.conf` has no
  port field, and a wildcard address has no meaning there. Anything else logs
  `dns takeover skipped` and leaves the file alone.
- The file becomes a single `nameserver <listen address>` line with a comment
  saying it is a takeover. The original is saved next to it as
  `/etc/resolv.conf.<slug>-backup` (mode `0600`) **before** the change.
- On a clean stop the original is put back exactly: a symlink stays a symlink
  with the same target (`/run/systemd/resolve/stub-resolv.conf` on most
  systems), a regular file keeps its bytes and mode, and a file that did not
  exist is removed again.
- A file that was a symlink is replaced by a new regular file, never written
  through: the target belongs to systemd-resolved. A regular file is edited in
  place (containers often bind-mount resolv.conf, which `rename()` cannot
  replace).
- **Crash recovery:** if the daemon dies, the backup stays behind and the file
  keeps pointing at the dead forwarder (fail closed: no DNS until you fix it).
  The next daemon start restores it first; otherwise run
  `maskwrightctl dns-restore` (root, works with no daemon), or
  `maskwrightctl dns-restore /path/to/resolv.conf` for `--resolvconf` runs.
- `--resolvconf PATH` points and restores another file instead. It exists for
  containers and the integration test; the default is the only one the system
  reads.
- **Not covered yet:** systemd-resolved keeps its per-link servers and
  NetworkManager keeps writing link DNS, so a resolved/NetworkManager system
  can ignore this file or rewrite it. That is M4.2b (resolved over D-Bus) and
  M4.2c (NetworkManager).

## The daemon's own lookups are separate

The daemon still resolves its IP-check endpoints with its own minimal marked
client (`src/net/dnsquery.c`), not through this listener. That keeps its checks
independent of whether a forwarder is configured, and avoids a bootstrap loop.

## Where this goes

- **M4.2b** points systemd-resolved at this listener over D-Bus (needs a
  dependency decision) and restores its settings.
- **M4.2c** does the same for NetworkManager.
- **M4.3** blocks the resolver ports for everything except this listener and
  makes the policy (site rules, mismatch halting in M7.3) live here.
- **M4.5** adds DoT and DoH upstreams on the same data path.

## Testing

- Unit: `ctest --test-dir build -R '^dns$'` runs the forwarder against a forked
  fake upstream over loopback (forwarding, wrong ID rejected, responses and
  garbage dropped).
- Unit: `ctest --test-dir build -R '^resolvconf$'` runs the takeover against
  temporary files: regular file with its mode, symlink, missing file, crash
  recovery, and every refusal (bad nameserver, second takeover, corrupt backup,
  our own marker without a backup).
- Integration: scenario F in `tests/integration/killswitch.sh` starts the daemon
  with the kill switch blocked and proves a plain query to the listener is
  answered while the same query sent directly is dropped. Scenario G takes over
  a resolv.conf, stops cleanly, kills the daemon and recovers with
  `dns-restore`, and checks that a listener off port 53 refuses the takeover.
