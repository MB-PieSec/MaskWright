# DNS

Status: the daemon has a local forwarder (M4.1). Pointing the system at it,
restoring the old settings, blocking leaks and encrypted upstreams are M4.2,
M4.3 and M4.5. Nothing is pointed at the listener yet, so enabling it changes
nothing on your machine by itself.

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

## The daemon's own lookups are separate

The daemon still resolves its IP-check endpoints with its own minimal marked
client (`src/net/dnsquery.c`), not through this listener. That keeps its checks
independent of whether a forwarder is configured, and avoids a bootstrap loop.

## Where this goes

- **M4.2** points systemd-resolved / NetworkManager / `/etc/resolv.conf` at
  this listener, remembers the original settings, and restores them on exit and
  panic.
- **M4.3** blocks the resolver ports for everything except this listener and
  makes the policy (site rules, mismatch halting in M7.3) live here.
- **M4.5** adds DoT and DoH upstreams on the same data path.

## Testing

- Unit: `ctest --test-dir build -R '^dns$'` runs the forwarder against a forked
  fake upstream over loopback (forwarding, wrong ID rejected, responses and
  garbage dropped).
- Integration: scenario F in `tests/integration/killswitch.sh` starts the daemon
  with the kill switch blocked and proves a plain query to the listener is
  answered while the same query sent directly is dropped.
