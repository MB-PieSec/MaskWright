# DNS

Status: the daemon has a local forwarder (M4.1) and can point `/etc/resolv.conf`
at it (M4.2a), plus systemd-resolved through `resolvectl` (M4.2b).
NetworkManager integration, leak rules and encrypted upstreams are M4.2c, M4.3
and M4.5a/b. The UI settings card is M5.7. Nothing is pointed at the listener
unless you ask for it with `--dns-takeover` or the takeover switch.

## From the UI (M5.7)

Settings → DNS settings drives the same forwarder over IPC (`dns-settings` /
`set-dns`): enable it, pick plain / DoH / DoT, enter the listen address and the
upstream, and optionally take the system over. Changes are applied immediately
and are persisted (M5.9): the daemon rewrites its settings file, so the same
setup comes back after a restart. The card mirrors the flags below, so the rest
of this document applies to both. Starting with `--dns-*` seeds the same
fields; the UI can replace them while the daemon runs.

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
- **M4.3 DNS leak rules:** when `--dns-takeover` is active, the kill-switch
  ruleset explicitly drops direct UDP/TCP port 53 and UDP/TCP port 853.
  The daemon's marked upstream sockets remain the only DNS/DoT path; loopback
  clients reach the local forwarder. This is a v1 rule, not an arbitrary-DoH
  hostname block (M4.5). `maskwrightctl fw dry-run --dns-takeover` prints it.
- **Nothing is logged per query.** Browsing hostnames never reach the event
  log; only the startup line, upstream failures, the shutdown line, and one
  line per newly blocked site (see below) appear.

## Site memory and mismatch halting (M7.3)

When the encrypted history is unlocked (M7.1) and the current public IP is
known, every query that is forwarded is reduced to its registrable domain with
the bundled Public Suffix List (M7.2) and remembered with the current IP. A
name that is remembered with a *different* IP is answered **REFUSED** and never
reaches the upstream: the halt F6 asks for. The daemon keeps the newest blocked
site (name, remembered identity, current identity) so the UI can explain it,
logs one line for it, and skips repeats of the same name so a retrying browser
does not reopen the dialog.

Not every name is a site:

- reverse and DNS-SD names (`.arpa`, `.local`) are left alone;
- the daemon's own endpoints (IP-check URLs, the geo URL, the DoH URL, the DoT
  host) are **exempt**. It resolves those through this very listener under DNS
  takeover, so checking them would block the IP check itself the moment the
  identity changed, and the kill switch would never learn the new address.

Known limits: only the first question of a packet is checked; a name that is
itself a public suffix or longer than a history record is forwarded unchecked;
and `maskwright-run`-style per-app intent is not distinguished.

## Acting on a blocked site (M7.4)

The dialog the daemon's mismatch opens offers three actions, all refused unless
the name is the one the daemon most recently blocked:

- **Allow once** adds the name to an in-memory allow list in the resolver
  (16 names at most). The store keeps the old IP, so the name is not
  re-recorded and the warning returns once the identity changes; the list is
  cleared on an IP change, a history lock/unlock, and a daemon restart.
- **Remember** rewrites the record to the current IP (`mw_history_put` +
  save): the site is treated as belonging to the new identity from now on.
- **Block** appends a `site <host> -> block` rule to the user rule set, saves
  it, and re-applies the rules, so the resolver refuses the name outright and
  the rule is visible and editable on the Rules page. Like every site rule it
  lives in the plaintext rules file.

The Site history page lists the store's records (paged over IPC, `host<TAB>ip`
lines), with per-site **Forget**, **Wipe history** behind a confirmation, and
**Export** to a plaintext `host<TAB>ip` file (mode 0600, atomic rename) with a
visible warning that the export is not encrypted.

## DNS-over-HTTPS upstream (M4.5a)

```
maskwright-daemon --dns-listen 127.0.0.1:53 \
    --dns-doh https://203.0.113.9:443/dns-query
```

- `--dns-doh` is mutually exclusive with `--dns-upstream`. It is not a fallback:
  if HTTPS fails or the resolver rejects the response, the query returns no DNS
  answer; plain UDP is never tried.
- The DoH URL must be HTTPS. libcurl verifies TLS certificates and hostnames,
  disables proxy environment variables and redirects, and uses a five-second
  connect / ten-second total timeout.
- Requests use HTTP POST with `Content-Type: application/dns-message`. Responses
  must be HTTP 200 and a bounded DNS wire message at least 12 bytes; transaction
  IDs, QR/opcode, and the existing reply-size rules are checked by the forwarder.
- The upstream HTTPS socket carries `MW_FW_MARK`, like the marked plain-DNS
  socket, so it remains allowed while the kill-switch rules block direct DNS.
  Hostnames are supported: they are resolved through the daemon's marked DNS
  client, while libcurl keeps the hostname for SNI and certificate checks. If
  system DNS has been taken over by this UDP-only forwarder, hostname bootstrap
  may fail; use an available system nameserver or avoid takeover during bootstrap.
  A literal IP only works when the resolver certificate is valid for that IP.

## DNS-over-TLS upstream (M4.5b)

```
maskwright-daemon --dns-listen 127.0.0.1:53 \
    --dns-dot one.one.one.one:853
```

- `--dns-dot` is mutually exclusive with `--dns-upstream` and `--dns-doh`.
  There is no plaintext fallback: a failed TLS or DNS exchange returns no answer.
- The endpoint is `HOST:PORT` (IPv6 literals use `[ADDR]:PORT`). A hostname is
  resolved once at daemon startup through the OS-configured DNS servers, before
  optional DNS takeover; this bootstrap lookup is not encrypted by DoT. Its
  addresses are used until restart. TLS verifies the certificate against the
  configured hostname/IP. TLS 1.2+ and the system CA store are used.
- Each query uses a marked TCP socket, a two-byte DNS length prefix, and a
  bounded DNS message. Connect and TLS I/O have a two-second readiness timeout.
  The daemon logs only whether the upstream answered, never the queried name.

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
- `--allow-ipv6-tunnel` is a kill-switch firewall option for IPv6-capable VPNs.
  By default the blocked ruleset drops every IPv6 packet. The opt-in adds
  interface-name globs for `tun*`, `wg*`, `ppp*`, `tap*`, and the common Linux
  tunnel prefixes, so IPv6 is accepted only on an output interface matching a
  tunnel name. Unrecognized virtual interfaces are not allowed until a future
  interface configuration task.
- `--resolvconf PATH` points and restores another file instead. It exists for
  containers and the integration test; the default is the only one the system
  reads.
- **Not covered yet:** systemd-resolved keeps its per-link servers and
  NetworkManager keeps writing link DNS, so a resolved/NetworkManager system
  can ignore this file or rewrite it. That is M4.2b (resolved over D-Bus) and
  M4.2c (NetworkManager).

## systemd-resolved (M4.2b)

On hosts where programs resolve through systemd-resolved (`nss-resolve`), editing
`/etc/resolv.conf` is not enough. With `--dns-takeover` the daemon also points
resolved itself at the forwarder, through the `resolvectl` CLI:

- Only interfaces that **currently carry a default route** are changed
  (`resolvectl dns <link> <listen address>`). `/proc/net/route` and
  `/proc/net/ipv6_route` are the source; loopback and routes without the UP flag
  (the throw routes some managers install for `::/0`) are ignored.
- These are **transient** settings, so the undo is the documented
  `resolvectl revert <link>` for the links we touched, on a clean stop.
  `/etc/systemd/resolved.conf` and per-link static configuration are never
  edited.
- The daemon **re-applies after netlink link/route events**. This matters twice:
  at boot the default route usually does not exist yet when the daemon starts,
  and DHCP or NetworkManager replaces the link's DNS whenever the network
  changes.
- No new dependency and no D-Bus client of our own (D7): `execve` of
  `resolvectl`, exit status only, never parsing its text. A missing or failing
  `resolvectl` is one warning line, not a fatal error — the forwarder keeps
  running and `resolv.conf` still points at it.
- **Recovery after a crash:** the setting lives in resolved's memory, so a
  crash leaves resolved pointed at a dead listener (fail closed). The next
  daemon start reapplies it, and stopping that one reverts it. With no daemon
  run again, `resolvectl revert <link>` or `systemctl restart
  systemd-resolved` clears it.
- **Not covered:** NetworkManager can re-apply its own DNS right after us
  (M4.2c), per-link `DNSOverTLS`/`DNSSEC` settings are left as they are (a link
  forcing DoT to our plain-UDP forwarder will fail), and a `resolvectl` CLI
  change would break the calls without breaking the rest of the daemon.

## The daemon's own lookups are separate

The daemon still resolves its IP-check endpoints with its own minimal marked
client (`src/net/dnsquery.c`), not through this listener. That keeps its checks
independent of whether a forwarder is configured, and avoids a bootstrap loop.

## Where this goes

- **M4.2c** does the same for NetworkManager (today it can re-apply its own DNS
  right after us).
- **M4.3** blocks the resolver ports for everything except this listener and
  makes the policy (site rules, site memory) live here. (Done; site memory in
  M7.3.)
- **M4.5a/b** provide DoH and DoT upstreams on the same data path.

## Testing

- Unit: `ctest --test-dir build -R '^dns$'` runs the forwarder against a forked
  fake upstream over loopback (forwarding, wrong ID rejected, responses and
  garbage dropped), the rule policy, and the site memory: a site seen with
  another IP is refused without upstream traffic, a new site is forwarded and
  then reported, the exempt list lets the daemon's own hosts through, and a
  locked store turns the check off.
- Unit: `ctest --test-dir build -R '^resolvconf$'` runs the takeover against
  temporary files: regular file with its mode, symlink, missing file, crash
  recovery, and every refusal (bad nameserver, second takeover, corrupt backup,
  our own marker without a backup).
- Unit: `ctest --test-dir build -R '^resolved$'` runs the default-route parser
  on kernel-table layouts (v4 and v6, dedupe, header and throw routes ignored,
  the cap), and checks that names parsed from the real `/proc` on the test
  machine are live interfaces.
- Integration: scenario F in `tests/integration/killswitch.sh` starts the daemon
  with the kill switch blocked and proves a plain query to the listener is
  answered while the same query sent directly is dropped. Scenario G takes over
  a resolv.conf, stops cleanly, kills the daemon and recovers with
  `dns-restore`, and checks that a listener off port 53 refuses the takeover.
  Scenario H puts a fake `resolvectl` first in `PATH` and checks the exact
  arguments: the default-route link is set, a new default route is picked up
  from the netlink event while running, and both links are reverted on exit.
  (The fake tests our wiring, not systemd's behaviour.)
