# Behavior baseline (task A4)

Recorded 2026-12-16 from the tree at `ce6217e` (A3 confirmed) with the
`build-audit/asan-gcc` Debug build (GCC, ASan+UBSan). This file is the
reference for later consistency checks. It records what the code does today,
including its rough edges; later tasks must state clearly when behavior
intentionally changes.

Updated 2026-12-18 for Batch C rework 6: the daemon creates and validates
`/run/<slug>` itself when missing, incremental IPC receives reset framed
state after each frame, accepted sockets fail closed if the requested send
buffer cannot be set, subscribers reject extra input, and runtime DNS
rollback/shutdown recovery failures are covered by tests.

Contents:

1. Screenshot baseline
2. Binary help / no-help behavior and exact usage text
3. IPC protocol and the complete command list
4. Command-line flags and environment variables
5. Settings file keys (`settings.conf`)
6. Who calls which IPC command (client usage map)
7. Recorded inconsistencies / candidate bugs
8. Daemon lock, DNS takeover and lifecycle

---

## 1. Screenshot baseline

Harness: `scripts/ui_shots.sh <build-dir>` renders every state in
`src/ui/demo.c` selected by `MW_UI_DEMO_STATE`, with `CUI_THEME=dark|light`,
`MW_UI_WINDOW_SIZE=1280x800|900x600`, `CUI_SCREENSHOT`, `CUI_SCREENSHOT_FRAMES=180`,
using `build-audit/asan-gcc/steadipie`. In demo mode the UI opens no daemon
socket. On a display smaller than 1280x800 the script starts a nested
`Xephyr :99 -screen 1600x1000` (the host display here is 1366x768).

- **50 states × 4 variants = 200 images** in `docs/screenshots/`.
  Naming: `<state>.png` (1280x800 dark), `<state>-light.png` (1280x800 light),
  `<state>-min.png` (900x600 dark), `<state>-min-light.png` (900x600 light).
- Non-state images: `hero-c-dark.png`, `hero-c-light.png` (hand-made,
  R3), `win-hello.png` (Windows hello window). `README.md` and
  `SHA256SUMS` are not images. Tracked total: 204 files before adding
  `SHA256SUMS` (203 PNGs + README).
- Hashes of every PNG recorded in `docs/screenshots/SHA256SUMS`
  (`cd docs/screenshots && sha256sum *.png > SHA256SUMS`; 203 entries).
- Re-render changed all 200 state PNG bytes compared with the previously
  committed images (`git diff --stat docs/screenshots`: 200 files changed);
  the two hero images and `win-hello.png` were unchanged.

States (50, in script order):

```
dashboard-unreachable, dashboard-loading, dashboard-inactive,
dashboard-protected, dashboard-reduced-motion, dashboard-paused,
dashboard-blocked-ip, dashboard-blocked-no-connection,
dashboard-reputation-flagged,
eventlog, eventlog-empty, eventlog-loading, eventlog-unsafe,
eventlog-unsafe-empty,
settings, settings-dns, settings-loading, settings-unsaved,
settings-network, settings-network-unsaved, settings-appearance,
settings-timezone, settings-reconnect, settings-unreachable,
profiles, profiles-empty, profiles-loading, profiles-unsaved,
rules, rules-empty, rules-loading, rules-unsaved,
apps, apps-empty, apps-loading, apps-unsaved,
browser, browser-empty, browser-loading, browser-unsaved,
leak, leak-empty, leak-loading,
history, history-empty, history-loading, history-unlocked,
history-unreachable, history-list, history-mismatch
```

`docs/screenshots/README.md` still documents 45 states / 180 images and an
older state list (see §7, BUG-003).

Verification run: `scripts/ui_shots.sh "$PWD/build-audit/asan-gcc"` exited 0;
200 PNGs written, all non-empty; log in `/tmp/opencode/a4-shots.log`.

---

## 2. Binary help / no-help behavior

All binaries built by CMake on Linux: `steadipie`, `steadipiectl`,
`steadipie-daemon`, `steadipie-run`, `steadipie-hotkey`,
`steadipie-native-host`. Windows cross-build binaries (built under
`build-win/`, not exercised under Wine in A4): `steadipie-win.exe`,
`steadipie-win-fw.exe`, `steadipie-win-svc.exe`, plus test executables.

| Binary | `--help` / `-h` behavior | Exit | Streams |
| --- | --- | --- | --- |
| `steadipiectl` | prints usage | 0 | usage on stderr, stdout empty |
| `steadipie-daemon` | prints usage | 0 | usage on stderr, stdout empty |
| `steadipie-hotkey` | prints usage | 0 | usage on stderr, stdout empty |
| `steadipie-run` | prints usage (same as no arguments; no special `--help` branch) | 2 | usage on stderr, stdout empty |
| `steadipie-native-host` | ignores every argument except `--socket PATH`; `--help` produces no output and waits on stdin until EOF | 0 | nothing |
| `steadipie` (UI) | ignores all CLI arguments; `--help` starts the GUI (timed out under `timeout 2`) | 124 (killed by timeout) | nothing |

Additional help/usage behavior:

- `steadipiectl --help` works only before a command; `fw`, `disarm`,
  `dns-restore` are dispatched before the global parser, so
  `steadipiectl fw --help` / `disarm --help` / `dns-restore --help` print
  usage and exit 2. `steadipiectl fw dry-run --help` likewise exits 2.
- `steadipiectl fw apply` without `--dev-revert-after` exits 2.
- `steadipie-daemon` unknown option prints usage and exits 1 (EXIT_FAILURE);
  `steadipie-hotkey` unknown option/argument prints usage and exits 2;
  `steadipie-run` unknown option prints usage and exits 2.
- UI debug-only env vars (compiled out with `NDEBUG`): `MW_UI_DEMO_STATE`
  (unknown name prints `unknown MW_UI_DEMO_STATE: <name>` and exits 1),
  `MW_UI_WINDOW_SIZE="WxH"` (`900..4096`; invalid values ignored; default
  1100x720).

### Exact usage text

`steadipiectl --help` (stderr):

```
usage: steadipiectl [--socket PATH] status
       steadipiectl fw dry-run [--pin IP:PORT]... [--allow-lan] [--dns-takeover] [--allow-ipv6-tunnel]
       steadipiectl fw apply --dev-revert-after SEC [--pin IP:PORT]... [--allow-lan] [--dns-takeover] [--allow-ipv6-tunnel]
       steadipiectl fw status
       steadipiectl disarm
       steadipiectl dns-restore [PATH]
       steadipiectl selftest [--drill]
       steadipiectl panic
       steadipiectl events-export [FILE]
```

`steadipie-daemon --help` (stderr):

```
usage: steadipie-daemon [--socket PATH] [--log PATH] [--profiles PATH] [--rules PATH] [--apps PATH] [--history PATH] [--endpoint URL]... [--interval SECONDS] [--geo-url URL] [--geo-db PATH]
       steadipie-daemon --kill-switch --expect-ip IP [--pin IP:PORT]... [--allow-lan] [--auto-resume SEC] [--fw-backend nft|mock] ...
       steadipie-daemon --dns-listen ADDR:PORT (--dns-upstream ADDR:PORT | --dns-doh HTTPS_URL | --dns-dot HOST:PORT) [--dns-takeover [--resolvconf PATH] [--nm-conf PATH]] ...
  --endpoint may be repeated (max 4); no endpoint is contacted by default.
  --interval is the fallback poll, 1-3600 seconds (default 5); network events trigger a check after 1s.
  --geo-url is an https:// URL containing {ip}; --geo-db is a MaxMind DB file.
  Use one geo source at most; neither is on by default.
  --dns-listen opens the plain-DNS forwarder and --dns-upstream is the
  server it forwards to (both literal IP:PORT; v6 in brackets). Or use --dns-doh for HTTPS or --dns-dot HOST:PORT for verified TLS. Port 53
  needs root, so the forwarder is off unless listen plus one upstream is given.
  --dns-takeover points steadipie at the forwarder and restores it when the
  daemon stops; it needs one listen address on port 53 (resolv.conf has
  no port field). It also points systemd-resolved at the forwarder when
  resolvectl is usable, and stops NetworkManager from changing DNS.
  --resolvconf and --nm-conf override those files, for containers and tests.
  The kill switch needs root with the nft backend; it holds traffic until the observed IP matches --expect-ip.
  --profiles is the profile file (default /var/lib/steadipie/profiles.conf);
  the UI writes it over IPC.
  --rules is the rule file (default /var/lib/steadipie/rules.conf);
  the UI writes it over IPC.
  --apps is the launchable app file (default /var/lib/steadipie/apps.conf);
  the Apps screen writes it over IPC.
  --history is the encrypted site history file (default
  /var/lib/steadipie/history.bin); it starts locked and site checks stay off
  until the UI unlocks it.
  --config is the settings file (default /var/lib/steadipie/settings.conf); it is loaded at startup and rewritten on every settings save.
  --cgroup-root is the cgroup v2 mount for per-app groups (default /sys/fs/cgroup).
```

`steadipie-run --help` and `steadipie-run` with no arguments (stderr, exit 2):

```
usage: steadipie-run [--socket PATH] [--cgroup-root PATH] [--netns]
            [--browser firefox|chromium] [--browser-root PATH]
            <profile> -- <command> [args...]
  Runs the command with the profile's timezone and locale in its
  environment, in the profile's cgroup group when the daemon
  prepared one. --netns isolates it in a private network
  namespace with loopback only (no external connectivity).
  --browser launches that browser kind with a dedicated
  per-profile profile directory and preset prefs/flags instead
  of a command (extra args after -- go to the browser).
```

`steadipie-hotkey --help` (stderr):

```
usage: steadipie-hotkey [--socket PATH] [--combo TEXT]
  combo: modifiers plus one key, e.g. Super+Shift+P (default Super+Shift+P)
```

`steadipiectl status` (stderr on failure; normal usage) shows current status
from the daemon; `steadipiectl fw dry-run` prints the nft ruleset to stdout.

Windows binaries (static usage from source; not runnable under Wine here):

- `steadipie-win-fw` (from `src/win/fw_main.c`):
  `<slug>-win-fw dry-run [--allow-lan] [--pin IP:PORT]... [--allow-interface NAME]... [--app-block PATH]... [--app-allow PATH]... [--app-only]`;
  `apply [same options] --dev-revert-after=<1..3600>`; `status | disarm`.
  No `--help` branch.
- `steadipie-win-svc` (from `src/win/svc_main.c`):
  `<slug>-win-svc install | uninstall | start | stop | status`. No
  `--help` branch; unknown args print usage and exit 2.
- `steadipie-win.exe` is the CUI window; `main(void)` style entry, no CLI
  arguments.

---

## 3. IPC protocol and command list

Implementation: `src/daemon/ipc_linux.c` (Unix socket) and
`src/daemon/ipc_win32.c` (named pipe). Requests are handled per connection in
`src/daemon/main.c` `handle_conn()`. A non-subscriber connection serves
exactly one request: once its reply is queued the daemon stops requesting
`POLLIN`, polls `POLLOUT` until the frame flushes, then closes; pipelined
requests are not read (the client gets at most the first reply and EOF).
`subscribe` keeps the connection open for pushed events.

Wire format (both directions):

```
2 bytes  version (big-endian) = MW_IPC_VERSION 1
4 bytes  body length (big-endian), max MW_IPC_MAX_BODY = 64 KiB
N bytes  JSON object body
```

- Linux socket path default `/run/<slug>/daemon.sock`; socket mode `0660`.
  Accepted daemon IPC sockets request a small kernel `SO_SNDBUF` (4096 bytes;
  the kernel may round/double/min-clamp it, so this is an approximate cap)
  so queued replies quickly apply `POLLOUT` backpressure instead of sitting
  in a large kernel buffer while the userspace one-frame queue stays empty.
  If that `setsockopt` fails the accepted connection is closed and the accept
  reports an error. The daemon takes a product-wide instance lock at
  `/run/<slug>/daemon.lock` before DNS/firewall/timezone/rules/socket setup
  (opened with `O_NOFOLLOW`, must be a regular file); a second daemon with
  any `--socket` value is rejected before those effects. `/run/<slug>` is
  created by systemd `RuntimeDirectory` (0750), by a test's private `/run`
  namespace, or by the daemon itself (`mkdir` 0750) when direct/manual
  startup finds it missing; an existing directory must not be a symlink,
  must be owned by root or the daemon user, and must not be group/world
  writable, otherwise startup fails with a recovery hint. The lock file may
  remain after clean exit.
- `SO_PEERCRED` pid/uid/gid collected on Linux (`mw_ipc_ctx_peer`); peer uid
  is used by `launch-prep` to chown the cgroup. The daemon does not reject
  clients by uid/gid.
- Request body must be a flat JSON object: `{"id":<uint>,"cmd":"<name>", ...}`.
  `id` and `cmd` are required for dispatch; replies echo the same `id`.
- Success reply: `{"id":N,"ok":1, ...fields}`. Error reply:
  `{"id":N,"ok":0,"error":"<text>"}`.
- `subscribe` success: `{"id":N,"ok":1,"subscribed":1}`, then the daemon keeps
  the connection open and pushes `ip-changed` events:
  `{"event":"ip-changed","ip":"...","family":<int>,"tunnel":<int>,"since":<uint>,"country":"...","city":"...","timezone":"..."[,"loc":"lat,lon"]}`
  (geo fields only when geo has data; `loc` only when coordinates exist).
  Subscribers share the daemon's 32 bounded IPC slots (`MW_IPC_PENDING`)
  with ordinary requests. Idle/incomplete requests expire after 2 s.
  Subscriber events use a one-frame output queue; while output is pending
  only `POLLOUT` is polled. `mw_ipc_conn_send` queues one frame and returns
  `MW_ERR_TIMEOUT` while it is queued, or `MW_ERR_BUSY` if a frame is already
  queued. Queued subscriber output expires 2 s after it is queued and the
  subscriber is closed/logged; a broadcast event hitting a full subscriber
  queue is dropped (logged) without closing the subscriber. A subscriber
  whose ack cannot be queued (busy/error) is not marked subscribed.
  Subscribers are push-only after subscribe: the connection polls `POLLIN`
  only to notice a peer close or reject an extra frame (closed and logged as
  unexpected input). Non-subscriber replies also flush via `POLLOUT` and are
  closed once the frame is delivered. `mw_ipc_conn_recv_nonblocking` resets
  its frame state after `MW_OK`, so a second call reads the next frame; the
  returned body pointer remains valid until the next receive call or close.
- Max flat JSON string value length `MW_JSON_STR_MAX = 4096`; numbers are
  unsigned ints in the parser.

### Commands (49 dispatches in `handle_conn`)

Notation: fields are exact JSON keys. "req" = request; "rep" = reply beyond
`id`/`ok`. Error text examples are exact where quoted.

#### Status, events, self-test

| Command | Request | Reply | Notes |
| --- | --- | --- | --- |
| `status` | none | `pid`, `version`, `status:"running"`, `ip`, `family` (0/4/6 int), `tunnel` (0/1), `since` (epoch s); optional geo: `country`, `region`, `city`, `timezone`, `loc` ("lat,lon" 6dp); when KS enabled: `killswitch` state name, `expected`, optional `pause_seconds`, optional `panic:1`; always `reputation` (`off`/`unknown`/`clean`/`flagged`), `reputation_detail` only when flagged with detail | `ip:""`/`family:0`/`since:0` before first valid IP |
| `events` | none | `events`: escaped tail of event log (max half `MW_JSON_STR_MAX` raw) | error `cannot read event log` |
| `events-export` | `offset` uint | `chunk`: escaped log page (<=1024 raw bytes), `next` uint | `missing export offset`; `cannot read event log` |
| `unsafe-periods` | none | `periods`: `"start|end|cause\n"` lines, ongoing last with `end=0` | max 32 stored periods |
| `selftest` | `index` uint; optional `drill` (any nonzero enables drill) | `count`, `index`, `name`, `status` (`pass`/`fail`/`warn`/`skip`), `title`, `detail`, `fix` | One check per request; `no such check` when `index >= count`; `count` = base + 1 when drill |

#### Settings and network

| Command | Request | Reply | Notes |
| --- | --- | --- | --- |
| `settings` | none | `interval` int seconds, `endpoint_count`, `endpoint0`..`endpointN-1`, `interfaces` (`"name kind\n"` lines, `kind` int) | interfaces from current system |
| `set-settings` | `interval` 1..3600, `endpoint_count` 0..4, `endpoint0..N-1` each https URL | none | Errors: `interval out of range`, `bad endpoint count`, `endpoint must be an https:// URL`; saves config |
| `kill-switch-settings` | none | `enabled` 0/1, `auto_resume` uint, `expected`, `allow_lan` 0/1, `allow_ipv6_tunnel` 0/1, `pin_count`, `pin0..`, `exempt_count`, `exempt0..` | pins omitted when disabled; expected `""` when disabled |
| `set-kill-switch` | `enabled` 0/1, `auto_resume` 0..86400, `allow_lan` 0/1, `allow_ipv6_tunnel` 0/1, `pin_count` 0..4, `pin0..`, `exempt_count` optional (default 0, max 16), `exempt0..` valid ifnames, `expected` valid IP required when `enabled=1` | none | Errors include `invalid kill switch settings`, `invalid LAN setting`, `invalid IPv6 setting`, `bad pinned endpoint count`, `invalid pinned endpoint`, `bad exempt interface count`, `invalid exempt interface`, `invalid expected IP`, `cannot arm kill switch`; disarming clears armed firewall |
| `reconnect-settings` | none | `enabled` 0/1, `argc`, `attempts`, `last_ok` 0/1, `last_age` seconds, `arg0..` | |
| `set-reconnect` | `enabled` 0/1, `argc` 0..8, `arg0..` strings | none | `invalid reconnect settings`, `missing reconnect argument`, `invalid reconnect command` |
| `reconnect-run` | none | `exit_ok` 0/1 | `no reconnect command is set`; runs command regardless of KS state |
| `dns-settings` | none | `enabled` 0/1, `mode` 0/1/2, `listening` 0/1, `takeover` 0/1, `listen`, `upstream`, `doh`, `dot` | `enabled` = forwarder handle open; `listening` mirrors it; `takeover` = `takeover_active` |
| `set-dns` | `enabled` 0/1, `mode` 0..2, `takeover` 0/1, `listen`, `upstream`, `doh`, `dot` strings | none | `mode 0` requires non-empty `upstream`, `mode 1` requires `doh` starting `https://`, `mode 2` requires non-empty `dot`; errors `invalid dns settings`, `cannot change dns settings`; transactional: failed enable closes new listener and restores previous listener/settings/takeover; disable restores system DNS first and only on success clears DNS fields, sets `dns_takeover = 0`, and saves; successful enable sets `dns_takeover` to the requested value in memory (and firewall config) then saves; failed restore keeps previous listener/config/takeover and retry state |
| `geo-settings` | none | `mode` 0/1/2, `url`, `path` | |
| `set-geo` | `mode` 0..2, `url`, `path` | none | mode 1 requires `https://` + `{ip}`; mode 2 opens MaxMind DB before swapping; errors `invalid geo settings`, `cannot change geo source` |
| `reputation-settings` | none | `enabled` 0/1, `count`, `url0..`, `result` (`off`/`unknown`/`clean`/`flagged`), `detail`, `ip`, `checked` 0/1, `age` seconds, `at` mono time | result reports `unknown` when enabled before first check |
| `set-reputation` | `enabled` 0/1, `count` 0..4 (enabled requires count>0), `url0..` valid | none | `invalid reputation settings`, `invalid reputation source`; fetches after reply when enabled |
| `reputation-run` | none | `result:"started"`; fetch runs after reply | errors `reputation check is off`, `no public IP known yet` |
| `appearance-settings` | none | `theme` 0..2 (0 light, 1 dark, 2 system), `accent` 0..7, `reduce_motion` 0/1 | |
| `set-appearance` | `theme` 0..`MW_APPEARANCE_THEME_MAX` (2), `accent` 0..`MW_APPEARANCE_ACCENT_MAX` (7), `reduce_motion` 0/1 | none | `invalid appearance settings` |

#### Profiles, rules, apps

| Command | Request | Reply | Notes |
| --- | --- | --- | --- |
| `profiles` | none | `count`, `profiles` (profile text) | |
| `set-profiles` | `profiles` text (<= `MW_PROFILE_TEXT_MAX` 3072) | none | parses + saves before applying; `missing profiles`, `bad profile list`, `cannot save profiles`; applies rules and profile-driven TZ |
| `rules` | none | `count`, `rules` (rule text) | |
| `set-rules` | `rules` text (<= `MW_RULE_TEXT_MAX` 16384) | none | `require-profile` target must exist: `rule names an unknown profile`; errors `missing rules`, `bad rule list`, `cannot save rules` |
| `apps` | none | `count`, `apps` (app text) | |
| `set-apps` | `apps` text (<= `MW_APP_TEXT_MAX` 3072) | none | every app's profile must exist: `app names an unknown profile`; errors `missing apps`, `bad app list`, `cannot save apps` |

#### Browser extension support

| Command | Request | Reply | Notes |
| --- | --- | --- | --- |
| `browser-context` | `host` valid DNS-ish hostname (lowercased, one trailing dot stripped, <=253) | `profile`, `tz`, `locale`, `lat`, `lon`, `country`, `seed` (uint FNV-1a), `mode` 0..3 | fields are strings (`""` = no override); jitter on lat/lon ±0.030° (4dp) deterministic per profile name; `bad host` |
| `site-visit` | `host` | `blocked` 0/1, `checked` 0/1, `site`, `seen_ip`, `now_ip`, `seen_where`, `now_where` (empty unless blocked) | mirrors resolver checking; `bad host` |
| `browser-status` | none | `mode` 0..3, `last_seen` epoch s, `contexts` count, `visits` count | |
| `set-browser-mode` | `mode` 0..3 | none | `invalid browser mode`; saves config |

#### Site history (encrypted)

| Command | Request | Reply | Notes |
| --- | --- | --- | --- |
| `history-status` | none | `locked` 0/1, `exists` 0/1, `count` | count only meaningful unlocked |
| `unlock-history` | `passphrase_hex` (even-length hex, decoded <256 bytes, no decoded byte <0x20) | none | errors `bad passphrase encoding`, `wrong passphrase`; clears allow-once list |
| `create-history` | `passphrase_hex` | none | `bad passphrase encoding`, `cannot create history` |
| `lock-history` | none | none | clears mismatch and allow-once list |
| `history-sites` | `offset` uint (optional, default 0; clamped to count) | `total`, `next`, `chunk` (`host\tip\n` lines) | `history locked` when locked |
| `forget-site` | `host` | none | `cannot forget site` |
| `wipe-history` | none | none | `cannot wipe history` |
| `site-mismatches` | none | `seq`, `site`, `seen_ip`, `seen_where`, `now_ip`, `now_where` | `site:""` when none pending |
| `site-action` | `site`, `mode` 0 allow once / 1 remember current IP / 2 add block rule | none | errors `invalid site action`, `history locked`, `no such mismatch`, `too many allowed sites` (max 16), `cannot remember site`, `rule list is full`, `cannot save the block rule`; allow/remember on a site already matching current IP are accepted no-ops; block strict |

#### Timezone and launcher

| Command | Request | Reply | Notes |
| --- | --- | --- | --- |
| `tz-status` | none | `readable` 0/1, `changed` 0/1, `revert_on_exit` 0/1, `follow_profile` 0/1, `original`, `applied`, `current` | |
| `tz-set` | `zone` IANA id | none | `missing zone`, `cannot set timezone` |
| `tz-restore` | none | none | `cannot restore timezone` |
| `tz-settings` | at least one of `revert_on_exit` 0/1, `follow_profile` 0/1 (absent field unchanged) | none | `invalid timezone setting`; saves config |
| `launch-prep` | `profile` (must exist; no `/`, and not `.`/`..`) | `group` path `"<slug>-run/<profile>"` | `missing profile`, `no such profile`, `profile cannot have a cgroup`, `cgroup path too long`, `cannot prepare cgroup`; chowns group and parent to peer uid |

#### Control / subscription

| Command | Request | Reply | Notes |
| --- | --- | --- | --- |
| `subscribe` | none | `subscribed:1`, then `ip-changed` events on same connection | `too many subscribers` (shared 32-slot IPC pool) |
| `pause` | `seconds` 1..86400 (`MW_KS_PAUSE_MAX`) | none | requires KS enabled: `kill switch is not enabled`; `pause seconds must be 1..86400`; failure `kill switch action failed` |
| `resume` | none | none | requires KS enabled; failure `kill switch action failed` |
| `panic` | none | none | requires KS enabled; forces blocked and reverts timezone; failure `kill switch action failed` |

Unknown command: `unknown command`.

---

## 4. Command-line flags and environment variables

### `steadipiectl`

Global: `--socket PATH` (parsed in global loop for `status`, `selftest`,
`panic`, `events-export`; usage line only shows it on `status`), `-h/--help`
(exit 0), `--drill` (only with `selftest`). Dispatch flags:

- `status` (default command): sends `{"id":1,"cmd":"status"}`; prints key
  fields; exits 1 when daemon unreachable.
- `fw dry-run [--pin IP:PORT]... [--allow-lan] [--dns-takeover] [--allow-ipv6-tunnel]`:
  prints ruleset to stdout; no root required; `--dev-revert-after` rejected.
- `fw apply --dev-revert-after SEC[=] [same options]`: root required
  (`this command needs root (try sudo)`), SEC 1..3600; applies rules,
  starts detached reverter, interactive `keep` cancels removal.
- `fw status`: root required; prints `armed: yes|no`.
- `disarm`: root required; clears nft rules; prints `disarmed`.
- `dns-restore [PATH]`: root required; restores default `/etc/resolv.conf`
  or given path from daemon backup; the backup stays when the restore fails
  (also the logged recovery path when a daemon restore cannot complete).
- `selftest [--drill]`: pages `selftest` requests with id 2 starting index 0;
  prints PASS/FAIL/WARN/SKIP and summary; exit 1 if any check fails.
- `panic`: sends `{"id":2,"cmd":"panic"}`; exit 1 on refusal/unreachable.
- `events-export [FILE]`: default `./steadipie-events.log`; atomic 0600 write
  via UI `export_events` helper (id 10); prints path on success.

### `steadipie-daemon`

All options must be followed by a value unless noted; unknown option prints
usage and exits 1; `--help`/`-h` exits 0.

| Flag | Value / range | Default | Notes |
| --- | --- | --- | --- |
| `--socket PATH` | path | `/run/<slug>/daemon.sock` | |
| `--log PATH` | path | `/var/log/<slug>/events.log` | |
| `--profiles PATH` | path | `/var/lib/<slug>/profiles.conf` | |
| `--rules PATH` | path | `/var/lib/<slug>/rules.conf` | |
| `--apps PATH` | path | `/var/lib/<slug>/apps.conf` | |
| `--history PATH` | path | `/var/lib/<slug>/history.bin` | |
| `--config PATH` | path | `/var/lib/<slug>/settings.conf` | loaded at startup, rewritten on settings save; missing from synopsis line 1 |
| `--endpoint URL` | repeatable up to 4; `https://`, <256 bytes | none | no default endpoint |
| `--interval SEC` | 1..3600 | 5 | fallback poll; overrides config |
| `--geo-url URL` | `https://`, contains `{ip}`, <256 | none | mutually exclusive with `--geo-db` |
| `--geo-db PATH` | <256 bytes | none | mutually exclusive with `--geo-url` |
| `--kill-switch` | flag | off | requires `--expect-ip` (or stored `ks_expected`? no: config is only read for KS when flag already set, and stored ks_expected can supply it); nft backend needs root |
| `--expect-ip IP` | IPv4/IPv6 | none | requires `--kill-switch` unless config sets KS enabled (it cannot) |
| `--pin IP:PORT` | repeatable max 4; IPv6 bracketed | none | requires `--kill-switch` |
| `--allow-lan` | flag | off | requires `--kill-switch` |
| `--allow-ipv6-tunnel` | flag | off | requires `--kill-switch`; omitted from synopsis line 2 |
| `--auto-resume SEC` | 0..86400 | 0 | requires `--kill-switch` |
| `--fw-backend nft\|mock` | string | `nft` | unknown name fails after parsing |
| `--dns-listen ADDR:PORT` | literal IP:port | off | needs exactly one of the three upstream flags; port 53 needs root |
| `--dns-upstream ADDR:PORT` | literal IP:port, v6 bracketed | none | mode 0 |
| `--dns-doh HTTPS_URL` | `https://` | none | mode 1 |
| `--dns-dot HOST:PORT` | host:port | none | mode 2 |
| `--dns-takeover` | flag | off | requires `--dns-listen`; points resolv.conf/resolved/NM at forwarder and restores on stop |
| `--resolvconf PATH` | path | `/etc/resolv.conf` | requires `--dns-takeover` |
| `--nm-conf PATH` | path | NM conf path | requires `--dns-takeover` |
| `--cgroup-root PATH` | path | `/sys/fs/cgroup` | documented in help footer, omitted from synopsis |

Default paths for files not passed via flags are computed with the product
slug. `--kill-switch` without any valid expected IP exits 1 with
`steadipie-daemon: --kill-switch needs --expect-ip`. Options `--expect-ip`,
`--pin`, `--allow-lan`, `--allow-ipv6-tunnel`, `--auto-resume` without
`--kill-switch` exit 1 (`... need --kill-switch`).

### `steadipie-run`

Options (any order, before `<profile>`): `--socket PATH`;
`--cgroup-root PATH` (default `/sys/fs/cgroup`); `--netns` (private network
namespace with loopback only); `--browser firefox|chromium` (optional `--`
and command; remaining args go to browser); `--browser-root PATH`. Positional
`<profile> -- <command> [args...]`; with `--browser`, `<profile>` alone is
enough. Exit 2 on usage errors, 1 on daemon/profile failures, child exit code
otherwise (netns setup failure exits 125). Environment set in child: `TZ` from
profile (custom/follow-ip; `system` unsets it), `LANG` and `LC_ALL` from
profile locale when non-empty. Browser dirs: `--browser-root`, else
`$XDG_DATA_HOME/<slug>/browsers`, else `$HOME/.local/share/<slug>/browsers`,
then `<profile>/<firefox|chromium>`. Reads `HOME`, `XDG_DATA_HOME`.

### `steadipie-hotkey`

`--socket PATH`; `--combo TEXT` (default `Super+Shift+P`); `-h/--help`
(exit 0). Unknown args exit 2. On `WAYLAND_DISPLAY` being set it warns (X11
grabbing not available under Wayland). On trigger sends
`{"id":38,"cmd":"panic"}` over IPC. Runs until exit; requires X11 display.

### `steadipie-native-host`

Parses only `--socket PATH`; every other argument (including Chromium's
origin argument) is ignored. Protocol: 4-byte little-endian length + JSON
body on stdin/stdout. Accepts flat JSON objects with string `cmd` and numeric
`id`; forwards the message byte-for-byte to the daemon over IPC and frames the
daemon's reply back; validates the reply has matching `id`. On failure replies
`{"id":N,"ok":0,"error":"..."}` with `daemon unreachable`, `daemon did not
answer`, `bad daemon reply`, or validation error strings from its own
validation; diagnostics on stderr only. Max message `MW_IPC_MAX_BODY` = 64 KiB.
No `--help`.

### `steadipie` (UI)

No CLI arguments used. Environment variables:

- `MW_UI_DEMO_STATE` (debug builds only): one of the 50 demo state names in
  §1; unknown prints `unknown MW_UI_DEMO_STATE: <name>` and exits 1. In demo
  mode no daemon socket is opened.
- `MW_UI_WINDOW_SIZE`: `"WxH"`, 900..4096 each, default 1100x720; invalid
  ignored.
- CUI library env vars observed in use: `CUI_THEME` (`dark`/`light`),
  `CUI_ACCENT`, `CUI_RENDERER` (`software`, `gpu`, `opengl`, backend name),
  `CUI_GPU`, `CUI_SCALE`, `CUI_SCREENSHOT`, `CUI_SCREENSHOT_FRAMES`.
- Uses `HOME`/XDG for platform settings; UI itself only uses the default
  socket path (`mw_ipc_default_path`), no `--socket` option.

### Other environment variables in the codebase

- `NOTIFY_SOCKET`: daemon `sd_notify` readiness (when set).
- `WAYLAND_DISPLAY`: hotkey warns on Wayland.
- `HOME`, `XDG_DATA_HOME`: launcher browser profile directory.
- Windows GUI uses service named pipe default path.

---

## 5. Settings file keys (`settings.conf`)

Format (`src/common/config.c`): plain text `key = value` per line; `#`
comments; whitespace trimmed; later duplicate keys win; max 256 entries,
line 1024 bytes, key 128 bytes, value 1024 bytes; missing file is not an
error; written atomically mode `0600` on every save. All keys are strings
parsed by `load_config`/`save_config` in `src/daemon/main.c`.

| Key | Read at startup | Written on save | Accepted values / meaning |
| --- | --- | --- | --- |
| `interval` | only if `--interval` flag absent | yes | 1..3600 seconds |
| `ui_theme` | yes | yes | 0 light, 1 dark, 2 system (`MW_APPEARANCE_THEME_MAX`=2); default daemon value 1 |
| `ui_accent` | yes | yes | 0..7 (`MW_APPEARANCE_ACCENT_MAX`=7) |
| `ui_reduce_motion` | yes | yes | 0/1 |
| `endpoint_count` | only if no `--endpoint` flags were given | yes | 0..4 |
| `endpoint0`..`endpoint3` | only if no `--endpoint` flags | yes | each must pass https URL validation; loading stops at first invalid |
| `geo_mode` | only if no `--geo-url`/`--geo-db` flag set | yes | 0 off, 1 online URL, 2 MaxMind DB |
| `geo_url` | with `geo_mode=1` | yes | `https://` containing `{ip}`, <256 |
| `geo_db` | with `geo_mode=2` | yes | <256 path; opened at startup, fatal if invalid |
| `reputation_count` | yes | yes | 0..4 |
| `reputation_enabled` | yes (with valid `reputation_count`) | yes | `"1"` = on |
| `reputation_url0`..`N` | yes | yes | valid reputation URLs; any invalid disables load of the list (warn) |
| `dns_listen` | only if no `--dns-listen` flag | yes | non-empty address:port; requires matching `dns_mode` and upstream field |
| `dns_mode` | with `dns_listen` | yes | 0 upstream, 1 doh, 2 dot |
| `dns_upstream` / `dns_doh` / `dns_dot` | with `dns_listen` | yes | strings; chosen mode requires its field |
| `dns_takeover` | with `dns_listen` | yes | `"1"` = on; tracks runtime takeover setting (updated in memory and saved on successful `set-dns`, including disable to `0`) |
| `dns_enabled` | **never read** | yes | written (`1` when listen text non-empty else `0`), no load path reads it |
| `reconnect_enabled` | yes | yes | `"1"` = on |
| `reconnect_argc` | yes | yes | 0..8 |
| `reconnect_arg0`..`N` | yes | yes | argv strings; invalid set is ignored with warning |
| `ks_enabled` | **never read** | yes | written `d->ks_enabled`; startup only honors KS fields when `--kill-switch` is passed |
| `ks_expected` | only when `--kill-switch` and no `--expect-ip` | yes | IPv4/IPv6; can satisfy required expected IP |
| `ks_auto_resume` | only when `--kill-switch` | yes | 0..86400 seconds |
| `ks_allow_lan` | only when `--kill-switch` | yes | `"1"` = on |
| `ks_allow_ipv6_tunnel` | only when `--kill-switch` | yes | `"1"` = on |
| `ks_pin_count` | only when `--kill-switch` | yes | 0..4 |
| `ks_pin0`..`N` | only when `--kill-switch` | yes | `IP:PORT` formatted (`mw_nft_pin_format`); invalid stops list |
| `ks_exempt_count` | only when `--kill-switch` | yes | 0..16 |
| `ks_exempt0`..`N` | only when `--kill-switch` | yes | valid interface names; invalid stops list |
| `tz_revert_on_exit` | yes | yes | 0/1, default 1 |
| `tz_follow_profile` | yes | yes | 0/1, default 0 |
| `tz_original` | yes | yes | valid IANA zone id; persisted original zone |
| `tz_applied` | yes | yes | valid IANA zone id; persisted applied zone for retry |
| `browser_mode` | yes | yes | 0..3, default 3 |

Note: `load_config` around `reputation_count` and `tz_original`/`tz_applied`;
`dns_enabled` and `ks_enabled` are write-only keys today (see §7, BUG-005).

---

## 6. Client usage map (IPC request ids)

IDs are per request and echoed by the daemon; there is no global id registry.

| Client | Commands and ids |
| --- | --- |
| UI (`src/ui/daemon_client.c`, `page_*.c`) | `status` 1; `events` 3; `unsafe-periods` 11; `events-export` 10; `settings`/`set-settings` 4; `kill-switch-settings`/`set-kill-switch` 6; `reconnect-settings`/`set-reconnect` 35; `reconnect-run` 36; `dns-settings`/`set-dns` 7; `geo-settings`/`set-geo` 8; `reputation-settings`/`set-reputation`/`reputation-run` 37; `appearance-settings`/`set-appearance` 9; `profiles`/`set-profiles` 5; `apps`/`set-apps` 26; `rules`/`set-rules` 12; `browser-status`/`set-browser-mode` 34; `selftest` `2010+index`; `history-status` 13; `unlock-history` 14; `create-history` 15; `lock-history` 16; `site-mismatches` 17; `history-sites` 18; `forget-site` 19; `wipe-history` 20; `site-action` 21; `tz-status` 22; `tz-set` 23; `tz-restore` 24; `tz-settings` 25; dashboard `pause`/`resume`/`panic` 2. The UI does not call `launch-prep` directly: Apps and Browser pages fork/exec the `<slug>-run` binary (`--socket`, optional `--netns`/`--browser`), which calls `profiles`, `status`, and `launch-prep` itself. |
| CLI (`src/cli/main.c`) | `status` 1; `selftest` 2; `panic` 2; `events-export` via UI helper 10 |
| Launcher (`src/launcher/main.c`) | `profiles` 1; `status` 1; `launch-prep` 1 |
| Hotkey (`src/hotkey/main.c`) | `panic` 38 |
| Native host | forwards extension payload id unchanged: `browser-context` 1, `site-visit` 2, `site-action` 3, `browser-status` 4; relays any valid flat message with `cmd` |
| Extension (`extension/*/background.js`) | `browser-context` 1; `site-visit` 2; `site-action` 3; `browser-status` 4 |
| Windows GUI (`src/win/main.c`) | `status` 1; `tz-status` 22; `tz-set` 23; `tz-restore` 24 |
| Windows service (`src/win/svc_main.c`) | serves `status`, `tz-status`, `tz-set`, `tz-restore` (same fields as Linux; fixed `revert_on_exit:1`, `follow_profile:0`) |
| Tests (`tests/test_daemon_controls.c`) | mostly matches UI, but uses `apps` 31 / `set-apps` 30, `tz-settings` 24, `tz-restore` 25, `browser-context` 32 (not consistent with UI ids; harmless per-connection) |

UI page → main operations:

- Dashboard: `status`, `events`, `unsafe-periods`, `pause`/`resume`/`panic`.
- Event log: `events`, `unsafe-periods`, `events-export`.
- Settings: `settings`/`set-settings`, `kill-switch-settings`/`set-kill-switch`,
  `reconnect-settings`/`set-reconnect`/`reconnect-run`,
  `dns-settings`/`set-dns`, `geo-settings`/`set-geo`,
  `reputation-settings`/`set-reputation`/`reputation-run`,
  `appearance-settings`/`set-appearance`, `tz-status`/`tz-set`/`tz-restore`/`tz-settings`.
- Profiles: `profiles`/`set-profiles`.
- Rules: `rules`/`set-rules` + `profiles` for names.
- Apps: `apps`/`set-apps` + `profiles`; launches via `steadipie-run` path.
- Browser: `browser-status`/`set-browser-mode` + `profiles`.
- Leak test: `selftest` paged by index (optionally `drill:1`).
- History: `history-status`, `unlock-history`/`create-history`,
  `lock-history`, `history-sites`, `forget-site`, `wipe-history`,
  `site-action`, `site-mismatches`, `rules` for block results.

---

## 7. Recorded inconsistencies / candidate bugs

These were recorded in `bugReports.md` as BUG-003..BUG-006 (no product code
changed in A4):

- **BUG-003 (S4)**: `docs/screenshots/README.md` is stale: says 45 states /
  180 images while the script and tree now have 50 states / 200 state images;
  says "eight dashboard states" while there are nine (omits
  `dashboard-reputation-flagged`); omits the `leak`, `leak-empty`,
  `leak-loading`, `settings-reconnect` states from its list.
- **BUG-004 (S4)**: help/usage handling is inconsistent across binaries:
  `steadipie-run --help` prints usage and exits 2 (not 0);
  `steadipie` ignores args and starts the GUI; `steadipie-native-host` ignores
  `--help` and all unknown args silently; `steadipie-daemon` synopsis omits
  `--config` (line 1), `--cgroup-root` (synopsis), and
  `--allow-ipv6-tunnel` (line 2) even though they are supported and described
  in the footer; `steadipiectl` synopsis shows `--socket` only for `status`
  and `steadipiectl fw/disarm/dns-restore --help` exit 2; Windows
  `win-fw`/`win-svc` have no `--help`.
- **BUG-005 (S4)**: persisted config keys are write-only:
  `dns_enabled` is saved by `save_config` but never read by `load_config`;
  `ks_enabled` is saved but startup only honors kill-switch keys when
  `--kill-switch` is given. (DNS still turns off/on correctly because
  `dns_listen` is cleared on disable and read on startup; the dead keys are
  confusing for anyone reading the settings file.)
- **BUG-006 (S4)**: IPC request ids are not consistent across clients/tests:
  `apps` 26 (UI) vs 30/31 (tests); `tz-settings` 25 / `tz-restore` 24 (UI) vs
  24/25 (tests); `browser-context` 1 (extension) vs 32 (tests); several
  unrelated commands reuse id 2. Harmless today because the daemon echoes ids
  per connection, but makes cross-client log/field comparisons harder.

---

## 8. Daemon lock, DNS takeover and lifecycle

- **Instance lock:** product-wide fixed `/run/<slug>/daemon.lock` (not
  `<socket>.lock`), acquired before DNS open, firewall init, timezone capture,
  rules apply, or IPC bind. Opened with `O_NOFOLLOW` and `fstat` regular-file
  check; `flock(LOCK_EX|LOCK_NB)` held for daemon lifetime. A duplicate with
  any `--socket` value exits before effects. `/run/<slug>` is created by the
  service's `RuntimeDirectory` (0750), by a test's private user/mount/net
  namespace with tmpfs `/run`, or by the daemon itself (`mkdir` 0750) when a
  direct/manual start finds it missing; an existing directory is opened with
  `O_DIRECTORY|O_NOFOLLOW`, must be owned by root or the daemon user, and
  must not be group/world writable (0750 or tighter), otherwise startup
  fails with a precise error. The lock file may remain after clean exit; the
  kernel lock is ownership.
- **Startup/shutdown:** post-lock startup failures call `startup_cleanup`,
  closing DNS, firewall, geodb, event log, signal fd, IPC server, and lock
  fd, and (when system state changed) attempting DNS takeover stop and
  timezone restore with failures logged and retry state retained. Normal
  shutdown stops takeover, reverts timezone if `tz_revert_on_exit`, closes
  DNS/IPC/eventlog, and closes the lock.
- **Restore-state retention:** `mw_rc_restore` unlinks its backup only when
  the original file is restored; `takeover_resolvconf` returns errors and
  retains captured state if rollback fails. `mw_nm_restore` keeps
  `nm->active` and the captured/backup state unless both file restore and
  `nmcli general reload` succeed; a failed apply rollback likewise keeps the
  backup/state. `mw_resolved_revert` keeps links whose `resolvectl revert`
  failed in the revert set and returns `MW_ERR_IO`; retry reverts only those
  links. No state is marked inactive/freed while unresolved. Runtime disable
  failure due to an `nmcli` reload error is retryable; shutdown with a failed
  `resolv.conf` restore leaves the on-disk backup, which the next start
  recovers before taking over again (covered in `tests/test_daemon_dns_runtime.c`).
- **Startup takeover:** `--dns-takeover` uses the same transactional takeover
  helper as runtime `set-dns`; errors are logged, and startup cleanup
  attempts/logs restore while retaining unresolved retry state.
- **Runtime DNS transaction:** `set-dns` enable failure (listener open or
  takeover) closes the new listener, restores previous listener/settings/
  takeover, and replies `cannot change dns settings`; if undoing a partial
  takeover fails, the new listener stays up while the error is logged/retained.
  Disable restores system DNS first; only on success does it clear
  listen/upstream/doh/dot, update `dns_takeover` to `0` (in memory and firewall
  config), and save. Successful enable updates `dns_takeover` to the requested
  value in memory before saving. If a restore fails, the previous
  listener/config/takeover and retry state remain and the reply is `cannot
  change dns settings`; the daemon logs the recovery command (`dns-restore`)
  rather than claiming the OS accepted the change.
