# Leak self-test (F13, M11.1)

`maskwrightctl selftest` asks the daemon to compare what the machine claims to
be with what it actually is. Each check prints **PASS**, **FAIL**, **WARN** or
**SKIP**, a plain explanation, and a fix step. Nothing is changed by a run
except the event log, which gets one summary line.

```
maskwrightctl selftest          # the checks
maskwrightctl selftest --drill  # also prove a simulated drop blocks
```

The command exits `0` when no check failed (warnings do not fail) and `1` when
a check failed or the daemon is unreachable, so scripts can use it.

There is no installed system service yet (packaging is M13.2), so `systemctl`
will not find the daemon. Run it from the build directory on a throwaway
socket with the mock firewall backend -- safe to copy-paste, it never touches
your real firewall:

```
d=/tmp/mw-selftest && rm -rf $d && mkdir -p $d
./build/maskwright-daemon --socket $d/daemon.sock --log $d/events.log \
  --profiles $d/profiles.conf --rules $d/rules.conf --apps $d/apps.conf \
  --history $d/history.bin --config $d/settings.conf \
  --kill-switch --expect-ip 198.51.100.7 --fw-backend mock & dp=$!
sleep 1
./build/maskwrightctl --socket $d/daemon.sock selftest --drill; echo "exit=$?"
kill $dp
```

To check a daemon you started yourself, pass its socket:
`maskwrightctl --socket /path/to/daemon.sock selftest`.

## Checks

| Check | What it compares |
|---|---|
| `public-ip` | The public IP the daemon last saw, and the IP the kill switch expects. A mismatch fails with both addresses. |
| `ipv6` | A global-scope IPv6 address outside loopback (read from `/proc/net/if_inet6`). Tunnel addresses pass; a physical one warns because the kill switch filters IPv6 only once it triggers. |
| `dns` | The local resolver is up and the system is pointed at it. A requested takeover that did not take effect fails; a resolver that is on while the system still uses its own servers warns. |
| `timezone` | The system zone against what the matching profile expects (custom, follow-IP, or restored original). Manual zones with no profile expectation pass. |
| `kill-switch` | Whether the kill switch is enabled, its state, and whether the firewall backend reports the rules a blocking state needs. Off and paused warn. |
| `webrtc` | Browser protection mode and the extension's last contact. Off or a missing/stale extension warns. **The daemon cannot see ICE candidates**; the Leak test screen (M11.2) gathers them inside the browser. |
| `locale` | The matching profile's locale. The daemon cannot see the browser's `Accept-Language`; M11.2 verifies it inside the browser. |
| `drill` | Only with `--drill`; see below. |

SKIP is not a pass. It means this side of the app cannot observe the fact, and
the detail says where it is checked instead.

## The drill

The drill proves the kill switch would block when the expected IP changes,
**without touching the real firewall**. A lost interface uses the same
blocking path; this is the safe simulation of it:

1. It opens a throwaway `mock` backend and copies the current kill-switch
   settings and expected IP into a private state machine.
2. It feeds a synthetic address of the same family (the last byte flipped).
   The state must become `blocked-ip-changed` and the mock must report the
   blocking ruleset installed.
3. It feeds the real expected IP back and resumes, then checks the mock state
   is `armed-ok` with no rules installed.

Nothing leaves the daemon process, so the drill is safe on a laptop with a live
VPN. It proves the wiring and the generated ruleset, not that the host kernel
accepted a real table; the daemon's normal startup already applies the real
rules, and the `kill-switch` check looks at what the real backend reports.

`maskwrightctl selftest` asks for one check per request (`index=N`) because the
IPC JSON is flat and has a member cap; the command pages through them. M11.2's
screen uses the same requests.

## Limits

- The self-test does not send test packets. It compares state and files the
  daemon already owns, plus `/proc/net/if_inet6`.
- The IPv6 finding is about addresses present on interfaces, not routes. If
  IPv6 is routed through your tunnel, say so in your own policy; disable IPv6
  when the tunnel does not carry it.
- Browser facts (WebRTC candidates, `Accept-Language`) and the UI screen are
  M11.2. The CLI says SKIP for them rather than guessing.
