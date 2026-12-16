# AGENTS.md — SteadiPie

> **The final product name is "SteadiPie"** (chosen 2026-12-16, task M13.3; binary slug `steadipie`). Never hardcode it — it comes from the branding variables. See [§14 Naming](#14-naming).

This file is the single source of truth for any AI coding agent working on this project. Read it fully before doing anything. If a request from the owner conflicts with this file, say so and ask which one wins. Do not silently pick.

---

## 0. THE MOST IMPORTANT RULE: TASK CONFIRMATION PROTOCOL

**Every task must be confirmed by the owner after it is done. No exceptions.**

1. **Work on exactly one task at a time.** A task is one item from `docs/PROGRESS.md` or one request from the owner. Never bundle tasks. Never start the next task "to save time."
2. **When the task is finished, STOP.** Do not continue to anything else. Post a completion report (template below) and wait.
3. **Wait for explicit confirmation.** Only an explicit reply from the owner such as "confirmed", "approved", or "next" counts. Silence, "looks ok I guess", or a question is **not** confirmation.
4. **If the owner reports a problem**, fix it inside the same task, then submit a new completion report and wait again.
5. **Commit only after confirmation.** One commit per confirmed task. Message format: `<area>: <what> (task <ID>)`. Do not push unless asked.
6. **Track status in `docs/PROGRESS.md`**, using only these states: `pending`, `in-progress`, `awaiting-confirmation`, `confirmed`. Never mark a task `confirmed` (here or in `reports.md`) before the owner has explicitly confirmed it in chat.
7. **Never claim something works if you did not run it.** If you could not test something (for example, Windows code written on Linux), say so plainly in the report.
8. **Every feature task must also deliver its UI.** A feature is not done if the user can only reach it from the CLI or by editing a file. Each task that adds user-facing behavior must include the screen or control for it (with its states: loading, success, error, daemon unreachable). If the UI cannot be built in the same task, the report must say why and name the exact later task that delivers it. "UI later" without a task ID is not acceptable.
9. **Every completion report must also be appended to `reports.md`.** This is the owner's existing file in the repo root (if it is not there, ask where it is; do not create a second one). Rules:
   - Append the **exact same report** you post in chat, as a new entry at the end of the file, **before** you ask for confirmation. Add the date and time on the entry's heading line.
   - The file is **append-only**. Never edit, reorder, or delete earlier entries.
   - After the owner explicitly confirms the task, add one line under that task's entry: `Confirmed by owner: <date>`. If the owner reports a problem, add the new report as a **new entry** (for example "Task M2.2 — revision 2") instead of rewriting the old one.
   - `reports.md` is committed together with the task's commit. A task with no `reports.md` entry is not finished.

### Completion report template

Use this exact structure after every task:

```
## Task <ID>: <title> — awaiting your confirmation

**What I did** (plain language, 3-6 sentences)
**Files changed** (list, with one line each)
**How I verified it** (exact commands run and their results)
**How YOU can verify it** (exact commands/steps for the owner to run)
**UI delivered** (which screen/control exposes this, or the later task ID that will)
**Not tested / known gaps** (be honest, "none" only if true)
**Risks or decisions I made** (anything you chose without asking)
**Proposed next task** (do NOT start it)
```

### Ask before you do any of these

- Adding any new dependency (library, tool, or package).
- Changing the architecture, IPC protocol, or file layout described here.
- Running firewall/network-changing code on the host machine (see [§9](#9-firewall-backends-and-safety-rules)).
- Anything destructive or hard to undo (deleting files, rewriting history, changing system settings).
- Deviating from this document in any way.

The owner is vibe coding. Explain what you did in plain language, keep each task small (aim for under roughly 300 changed lines), and do not refactor code outside the task's scope.

---

## 1. Project overview

**What it is:** A desktop app written in C that keeps a user's network identity *consistent and leak-free*. It builds on top of the connection the user already has (a VPN or their own IP) and makes sure everything around that IP (DNS, IPv6, WebRTC, timezone, locale, geolocation, browser fingerprint) matches it, and that nothing leaks if the connection changes or drops.

**What it is not:**

- It does **NOT spoof the IP address.** The IP is whatever the user's connection gives them. Everything else is aligned to it. This is a hard boundary (see [§2](#2-scope-and-hard-boundaries)).
- It is not a VPN client. It detects and works with any VPN by watching network interfaces.
- It is not an anonymity guarantee. Be honest about limits in the UI and docs.

**The central idea:** *everything revolves around the current public IP.* The app watches it, derives the expected region/timezone/locale from it, and enforces consistency. A "profile" bundles these settings so a user can have one identity per website or group of websites.

**Platforms:** Linux is the priority and the only platform the owner can test. Windows comes second. Build and test on Linux first. Design every OS-specific piece behind an interface so Windows can be added later.

---

## 2. Scope and hard boundaries

The agent must never implement:

- IP address spoofing or forging packet source addresses.
- Anything that intercepts, decrypts, or inspects other people's traffic.
- Malware-like behavior: hidden persistence, hiding from the user, self-propagation, credential harvesting.
- Telemetry, analytics, crash reporting, or any phone-home behavior. The only network requests the app makes are the user-configured ones (IP-check endpoints, optional geo lookup, optional reputation check).
- Bypassing the user's own firewall or OS protections without the user's explicit action.

Everything the app does must be visible to the user: rules it adds, settings it changes, and its network requests must all appear in the event log.

---

## 3. Tech stack

| Part | Choice |
|---|---|
| Language | **C99** (CUI is C99; do not use C11/GNU-only features unless wrapped and approved) |
| Build | **CMake ≥ 3.14** |
| UI | **CUI** native components for C: https://yappologistic.github.io/CUI/ |
| Linux window backend | X11 by default; Wayland available with `-DCUI_PLATFORM=wayland` |
| Linux firewall | **nftables** (dedicated table, see [§9](#9-firewall-backends-and-safety-rules)) |
| Windows firewall (later) | Windows Filtering Platform (WFP) |
| Crypto | **libsodium** (approved dependency) |
| Browser side | WebExtension (JavaScript) for Firefox and Chromium + a native messaging host written in C |
| Tests | CTest + a tiny in-repo C test harness (no heavy framework) |

### CUI rules

- Add CUI with `add_subdirectory(third_party/CUI)` or `FetchContent` **pinned to a release tag**, never a moving branch, so builds stay reproducible. Ask the owner which tag.
- CUI is **immediate mode**: UI state lives in plain C variables, widgets are function calls every frame. Containers use block syntax. Do not `return`, `break`, or `goto` out of a CUI block (the block's end would not run). Use the explicit `_begin/_end` functions when early exit is needed.
- **Read the CUI docs and headers before using any component. Do not invent function names.** If a component you need does not exist, ask the owner.
- Call `cui_app_target(<target>)` in CMake so the app is built correctly (no console window on Windows, small binary).
- **The UI process never runs as root.** See [§4](#4-architecture).

### Dependencies policy

Minimal. Every new dependency needs owner approval, a one-line reason, and its license. Prefer the standard library and small single-purpose code over big libraries.

---

## 4. Architecture

Three parts, plus a CLI:

```
┌────────────────────────────┐      ┌──────────────────────────┐
│  UI app  (CUI, normal user)│◄────►│  Daemon  (privileged)    │
└────────────────────────────┘ IPC  │  - IP monitor            │
┌────────────────────────────┐      │  - firewall / kill switch│
│  CLI  (steadipiectl)      │◄────►│  - DNS resolver/forwarder│
└────────────────────────────┘      │  - profiles & rules      │
┌────────────────────────────┐      │  - encrypted history     │
│  Browser extension         │      │  - timezone manager      │
│        │ native messaging  │      │  - leak self-test        │
│  Native messaging host ────┼─────►│                          │
└────────────────────────────┘      └──────────────────────────┘
```

### Why split

Firewall changes require root. A GUI must never run as root. The daemon also keeps the kill switch working if the UI crashes. **The kill switch must never depend on the UI being alive.**

### Daemon

- Runs as a system service (systemd unit on Linux; Windows Service later).
- Linux: after startup, drop every capability except what it needs (`CAP_NET_ADMIN`, and `CAP_NET_BIND_SERVICE` only if the DNS component needs port 53).
- Owns all state-changing operations. UI, CLI, and extension are only clients and can only *request* changes.

### IPC

- Linux: Unix domain socket (for example `/run/<product>/daemon.sock`), mode `0660`, group-restricted. Authenticate clients with `SO_PEERCRED`.
- Windows (later): named pipe with an explicit ACL.
- Protocol: length-prefixed messages with a small JSON body (`{"id":..., "cmd":..., "args":{...}}` and matching replies/events). Hard maximum message size. Version field from day one.
- Treat all IPC input as hostile: validate lengths, types, and ranges. **Fuzz the parser** (see [§12](#12-testing-strategy)).
- The daemon pushes events to subscribed clients (IP changed, kill switch state changed, site warning, leak test result).

### Module layout (suggested)

```
include/mw/            public headers (prefix mw_)
src/common/            logging, errors, memory helpers, json, config
src/daemon/            main loop, ipc server, state machine
src/net/ipmon.c        public IP + interface monitoring
src/net/geo.c          IP -> region/timezone/locale
src/net/dns.c          local resolver/forwarder
src/fw/fw.h            firewall backend interface (vtable)
src/fw/fw_nft.c        Linux nftables backend
src/fw/fw_wfp.c        Windows WFP backend (later)
src/core/profile.c     profiles
src/core/rules.c       site->profile / app->profile rules
src/core/history.c     encrypted site history
src/core/tz.c          timezone manager
src/core/leakcheck.c   self-test
src/launcher/          per-app launcher (Tier 2)
src/native_host/       native messaging host for the extension
src/ui/                CUI application
src/cli/               steadipiectl
extension/             WebExtension
tests/                 unit + integration
docs/                  PROGRESS.md, decisions, user docs
```

All OS-specific code sits behind interfaces (`mw_fw_backend`, `mw_tz_backend`, `mw_net_backend`). Windows must be addable without touching core logic.

---

## 5. Protection tiers

This is how the app handles browsers *and* native apps:

| Tier | Scope | Covers |
|---|---|---|
| **1. Network** | Every app on the machine | Kill switch, IP monitoring, DNS enforcement, IPv6 handling, split tunneling rules, adapter/firewall layer |
| **2. Process** | Apps launched through the app | Timezone/locale env vars, per-app firewall rules (cgroup on Linux, app-path on Windows), optional network namespace |
| **3. Browser** | Browsers only | Geolocation, WebRTC, per-site timezone, fingerprint consistency |

Native desktop apps (terminal tools, Electron apps, and so on) get Tier 1 automatically. Tier 2 applies only when launched through `steadipie-run <profile> -- <command>`. Be honest about this in the UI: "protected at network level" vs "fully profiled."

---

## 6. Feature specifications

Implement in the milestone order from [§13](#13-milestones-and-tasks). Each feature below lists requirements and acceptance criteria.

### F1. IP monitoring (the core)

- Determine the **public IP as seen from the internet** by querying user-configured HTTPS endpoints. Use more than one and compare, if configured.
- Detect changes quickly: use OS events (Linux: netlink link/address/route events) **and** periodic polling. Poll interval is configurable.
- **No default phone-home.** On first run, the user picks the endpoints (or enters their own server). Ship a documented list of suggestions, not a silent default.
- Output a structured `mw_ip_state`: ip, family, timestamp, interface, whether it is through a tunnel interface (`tun*`, `wg*`, `ppp*`, `tap*`, and similar), and geo info (F2).
- Expose IP-changed events over IPC.

*Accept when:* switching VPN on/off or changing server produces an event within a few seconds, and the event is logged.

### F2. Geo derivation and geolocation protection

- Derive from the IP: country, region, approximate coordinates, IANA timezone ID, primary language/locale.
- Source must be configurable: an offline database file the user supplies/updates (preferred) or an online endpoint. **Check the database license before bundling anything. Ask the owner.**
- Geolocation spoofing happens in **Tier 3 only** (browser): the extension overrides `navigator.geolocation` to return the IP-derived approximate location. System-level location services (GeoClue on Linux) are not spoofed; offer an option to disable them.
- Always spoof to **city-level approximate** coordinates with small jitter, fixed per profile (stable across visits, see F17).

### F3. WebRTC protection

- Extension: use the browser privacy API for WebRTC IP handling policy (Chromium `chrome.privacy.network.webRTCIPHandlingPolicy`; Firefox `browser.privacy.network.webRTCIPHandlingPolicy`) set to the most restrictive non-breaking mode. Verify each browser's current API before relying on it.
- Hardened profile mode: launch the browser with the equivalent flags/prefs.
- The leak self-test (F13) must verify the result by checking what ICE candidates are exposed.

### F4. DNS leak protection

- The daemon runs a **local resolver/forwarder** and points the system at it. All DNS goes through it and out via the tunnel to the user-chosen resolver.
- Firewall rules block all port 53/853 traffic that does not originate from the daemon's resolver. Handle `systemd-resolved`, NetworkManager, and `/etc/resolv.conf` explicitly and restore them on exit.
- Supports upstream plain DNS through the tunnel, DoT, and DoH (F16).
- *Accept when:* a DNS leak test from inside the browser shows only the configured resolver, and killing the tunnel stops all DNS.

### F5. Timezone and date alignment

- Modes per profile: `follow-ip`, `system` (original), `custom:<IANA id>`.
- **System-wide:** a global toggle. Changing it must store the original timezone first and revert **immediately** on toggle or panic. Revert must also happen automatically on daemon shutdown (configurable).
- Change **timezone only. Never change the actual clock time** or touch NTP. Linux uses the `org.freedesktop.timedate1` D-Bus API (avoid shelling out); Windows later.
- **Per-site timezone:** browser only (extension overrides `Date`/`Intl` behavior for matching sites). The OS has one clock, so true per-site system timezones are impossible. Say so in the UI.
- **Per-app timezone:** Tier 2 only, via the `TZ` env var at launch (Linux). Some apps ignore it; document that.

### F6. Site memory and mismatch warning

- Record, per registrable domain (use a bundled Public Suffix List): the public IP (and/or profile) it was visited with, first/last seen.
- Sources of site visits: (a) extension reports navigations (accurate), (b) the daemon's DNS resolver (covers non-browser apps).
- When a site is requested while the current IP differs from the remembered one, **halt before the connection is made**: the resolver withholds the answer and the extension shows an interstitial page. The UI shows a dialog.
- The warning must be **descriptive**: which site, which IP/region it was last used with, which IP/region is active now, *why this matters* (account/session linking and fraud-detection flags), and the options:
  1. Go back / switch to the remembered IP or profile (with steps on how).
  2. Allow once.
  3. Allow and remember this IP for the site.
  4. Block this site.
- **Encrypted at rest.** libsodium: Argon2id key derivation from a passphrase (or OS keyring, ask the owner), XChaCha20-Poly1305 (secretstream) file format with a versioned header. Zero key material with `sodium_memzero`. While locked, site checks are disabled and the UI shows a clear banner. The kill switch is unaffected by lock state.
- Provide "export", "wipe history", and per-site "forget" actions. Store hostnames only, never full URLs, paths, or queries.

### F7. Split tunneling and rules

- Rules are firewall-style and ordered: `match (site | domain pattern | app | cgroup) -> action (require profile X | require IP/region Y | block | direct)`.
- Compile rules to firewall backend rules and/or resolver policy. Provide a **rule compiler with golden tests** (rules in, expected nft text out).
- Rules must be listable, editable, reorderable, and importable/exportable as plain text.
- Be explicit in the UI about what can and cannot be enforced per match type. Site rules are enforced via resolver and extension. App rules need Tier 2 launch.

### F8. Kill switch

State machine (implement exactly, with unit tests for every transition):

```
INIT -> ARMED_OK -> BLOCKED_IP_CHANGED
                 -> BLOCKED_NO_CONNECTION
                 -> PAUSED_BY_USER
```

- On a sudden IP change or connection loss: **immediately drop all traffic**, except:
  - loopback,
  - traffic to the **pinned VPN endpoint** (so the VPN can reconnect). This is a deliberate, documented exception, without it the tunnel could never come back,
  - LAN traffic only if the user enabled it.
- Resume is user-confirmed by default. Optional auto-resume if the original expected IP returns within N seconds.
- Kill switch rules must be **persistent across daemon crashes**. If the daemon dies, the firewall stays blocked. Fail closed.
- Provide "pause" (explicit, timed, loudly shown in the UI and logged).

### F9. Adapter and firewall layer

- Do **not** write a kernel driver. Use the OS firewall (nftables / WFP).
- Enumerate interfaces; classify them as physical or tunnel; the user can choose *all* or *selected* interfaces to protect.
- New virtual adapters (a VPN connecting creates one) are detected via netlink events and classified in real time. Rules must cover them with **no gap** between interface creation and rule application (match on interface groups/names, not only on existing indexes).

### F10. UI (CUI)

Screens: Dashboard (current IP, region, tunnel, state, big status indicator), Profiles, Rules, Site history (with lock/unlock), Apps (launcher), Leak test, Event log, Settings. Always show clearly whether the kill switch is armed.

- The UI shows what the daemon reports and never assumes. If the daemon is unreachable, show a red, unmissable state.
- Dangerous actions (pause kill switch, wipe history) need a confirmation dialog.
- All UI strings live in one table so translation is possible later.
- **Every user-facing feature in this document must be reachable from the UI.** The CLI is an extra, not a substitute. Each feature's UI is delivered in the same task as the feature, or in a named later task (see [§0](#0-the-most-important-rule-task-confirmation-protocol), rule 8).

### F11. Identity profiles (central concept)

A profile bundles: expected IP/region (or "follow current"), timezone mode, locale/languages, geolocation (city + jitter seed), browser fingerprint seed (F17), resolver choice, and firewall policy. Rules (F7) map sites/apps to profiles.

### F12. Fail-closed at boot

- At boot, before the VPN is up, the firewall must already block everything except the VPN endpoint, loopback, and what the user whitelisted. Linux: a systemd unit ordered *before* `network-pre.target`/network startup that loads the persistent ruleset. Windows: persistent WFP filters.
- Document the failure mode honestly: if the VPN never connects, the machine has no internet until the user acts. Provide a clear recovery command.

### F13. Leak self-test

One button and one CLI command (`steadipiectl selftest`). Compares: public IP (v4 and v6), DNS resolver seen, WebRTC candidates, timezone, locale/`Accept-Language`, and kill-switch rule presence. Report PASS/FAIL per check with a plain explanation of any mismatch and how to fix it. Include a **kill switch drill** that simulates interface loss in a safe, reversible way.

### F14. Locale and language consistency

Align `LANG/LC_*` (Tier 2), browser `Accept-Language` and `navigator.language(s)` (Tier 3), and date/number formats to the profile's region. Keep this a derived setting that the user can override.

### F15. IPv6 handling

Default: block all IPv6 outside the tunnel. If the tunnel carries IPv6, allow it only via the tunnel. IPv6 is the most common leak; test it explicitly.

### F16. DNS over HTTPS/TLS enforcement

Daemon resolver speaks DoT and DoH to the user-chosen upstream **through the tunnel**. Pin the resolver; block everything else on port 853/53. (Blocking arbitrary DoH to unknown hosts is out of scope for v1.)

### F17. Fingerprint consistency

Principle: **stable beats random.** A given profile always presents the same values. Extension-level: user agent consistency, screen/timezone/language coherence, canvas/audio noise with a **per-profile fixed seed** (not per-session random). Document that script-level overrides can be detected by advanced fingerprinting, and do not promise more than that.

### F18. VPN reconnect and server pinning

- The app does not run the VPN. It supports a **user-configured reconnect command** (for example `wg-quick up wg0`), executed without a shell (argument array), only on user-enabled auto-reconnect.
- **Pinning:** the firewall allows only the pinned endpoint IP:port outside the tunnel, so the VPN can only reconnect to the same server.

### F19. IP reputation check (optional, off by default)

Queries a user-configured service to warn if the current IP is flagged as datacenter/blacklisted. Off by default; shows what will be sent before first use.

### F20. Event log

Append-only, local, with severity levels. Records every state change, rule applied, setting changed, network request made by the app, and kill switch event, with timestamps. No sensitive data (no full URLs). Viewable in the UI and exportable. Includes an "unsafe moments" timeline (any period when protection was down).

### F21. Panic

One action that instantly blocks all traffic and reverts timezone: UI button, `steadipiectl panic`, and an optional keyboard shortcut. CUI shortcuts work only while the window is focused; a global hotkey needs a separate session helper, so that is a later, separately approved task.

### F22. Per-app rules and launcher (Tier 2)

- `steadipie-run <profile> -- <cmd> [args]`: launches the app in a dedicated cgroup (Linux cgroup v2) so firewall rules can match it, sets `TZ`/`LANG`/`LC_*` from the profile, and optionally launches it in a network namespace.
- Windows later: WFP app-path conditions.
- Never use `system()` or shell strings. Use `execve`-style argument arrays.

---

## 7. Browser extension

- Firefox and Chromium from the start (Manifest V3 for Chromium; check Firefox's current support).
- Responsibilities: WebRTC policy, geolocation/timezone/locale overrides (injected at `document_start` in the page's main world), reporting navigated hostnames (hostname only) to the daemon, showing the mismatch interstitial.
- Talks to the daemon **only through the native messaging host** (a small C program). The host validates every message and forwards over IPC. No network access from the extension to anything but the user's browsing.
- Hardened-profile mode (option 2 in the design): a launcher that starts a dedicated browser profile with preset prefs/flags. The user chooses extension mode, hardened-profile mode, or both. Watch for conflicts. For example, some "resist fingerprinting" browser settings force UTC and would break timezone alignment. Test it and document.
- Minimum permissions. Explain each requested permission in `extension/README.md`.

---

## 8. Security requirements

- Compile with `-Wall -Wextra -Wpedantic -Werror`, `-fstack-protector-strong`, `-D_FORTIFY_SOURCE=2`, PIE, full RELRO. Debug builds also use **ASan + UBSan**.
- Forbidden functions: `gets`, `strcpy`, `strcat`, `sprintf`, `system`, `popen`. Use bounded alternatives. Every external input (IPC, config files, extension messages, DNS replies, HTTP responses) is validated for length and format.
- Never pass user-controlled data through a shell. External commands use `execve` with an argument vector.
- All integer arithmetic on sizes is checked for overflow. All allocations are checked.
- Secrets (keys, passphrases) live in memory as briefly as possible and are wiped with `sodium_memzero`. Never log secrets.
- Config and history files: created with restrictive permissions (`0600`), written atomically (write temp + fsync + rename).
- The daemon never trusts the UI. The UI cannot change anything the daemon refuses.
- Update `docs/THREAT_MODEL.md` whenever the architecture changes: what the app protects against, and honestly, what it does not.

---

## 9. Firewall backends and safety rules

**Firewall code can lock the owner out of their own machine. Treat it as the highest-risk code in the project.**

Linux nftables rules:

- Use **one dedicated table** (for example `inet <product>`). Never flush, edit, or delete tables you did not create.
- Generate the full ruleset as text and load it **atomically** (`nft -f`, run via `execve`, not a shell) so there is no half-applied state.
- Always allow loopback. Always allow the daemon's own sockets as designed.
- Keep a **backend interface** (`mw_fw_backend`) so a mock backend can be used in tests and a WFP backend added later.

Mandatory dev safety features (build these in the first firewall task):

1. **`--dry-run`**: print the ruleset without applying it.
2. **`--dev-revert-after=<seconds>`**: apply rules, then automatically remove them after N seconds unless confirmed. Use this for every manual test.
3. **`steadipiectl disarm`**: emergency removal of the kill switch, always available locally.
4. **Never test firewall changes on the host network without the revert timer.** Preferred test environments: network namespaces (`ip netns`) or a VM. Ask the owner before touching the host.

---

## 10. Privacy requirements

- No telemetry. No update checks unless the owner approves and the user opts in.
- Logs and history store **hostnames only**.
- The history file is encrypted (F6). Provide wipe/export.
- The app lists, in the UI, every external endpoint it can contact and why.
- The IP-check / geo / reputation endpoints are user-chosen. Warn that contacting a third party reveals the IP to it, and allow the user's own server.

---

## 11. Coding standards

- C99. `snake_case`. Public symbols are prefixed with `mw_` (or the macro-driven prefix, see [§14](#14-naming)). One header per module with a clear contract comment.
- Functions return explicit error codes (`mw_err`), never silently fail. No global mutable state except in clearly marked singletons (daemon context). No hidden `exit()` inside library code.
- Keep functions short and single-purpose. Comment *why*, not *what*. Explain every non-obvious OS call.
- No dead code, no commented-out blocks, no TODOs without a task ID.
- Platform-specific code goes in `*_linux.c` / `*_win32.c` behind the interfaces.
- Build commands the owner will use:

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
ctest --test-dir build --output-on-failure
```

---

## 12. Testing strategy

- **Unit tests** (no root, no network): JSON/IPC parser, rule compiler (golden files), kill switch state machine, history file format and crypto round-trip, profile logic, PSL domain extraction, geo mapping.
- **Fuzzing:** the IPC message parser and the native messaging input (libFuzzer or AFL, ask before adding the tool).
- **Integration tests** (need root): run only inside a **network namespace or VM**, in `tests/integration/*.sh`. Never run them on the host by default. They must refuse to run unless an explicit `MW_ALLOW_INTEGRATION=1` is set.
- **Mock backends** (`fw_mock`, `net_mock`) so logic can be tested without touching the real system.
- Every task's completion report lists exactly which tests were run and their results.

---

## 13. Milestones and tasks

Each numbered item is **one task** and needs owner confirmation before the next ([§0](#0-the-most-important-rule-task-confirmation-protocol)). Create `docs/PROGRESS.md` from this list in task M0.1. The agent may propose splitting a task but not merging tasks.

**M0: Foundation**
- M0.1 Repo scaffold, CMake, compiler flags, `docs/PROGRESS.md`, `docs/THREAT_MODEL.md` stub, branding macro ([§14](#14-naming))
- M0.2 Add CUI (pinned), a hello window, confirm it builds and runs on Linux
- M0.3 Common library: logging, error codes, safe memory helpers, config loader
- M0.4 Test harness + CI-style script (`ctest`, ASan/UBSan debug preset)

**M1: Daemon and IPC**
- M1.1 Daemon skeleton, main loop, signal handling, systemd unit (not enabled yet)
- M1.2 IPC server/client library (Unix socket, `SO_PEERCRED`, framing, versioning)
- M1.3 IPC parser unit tests + fuzz target
- M1.4 `steadipiectl status` talking to the daemon

**M2: IP monitor**
- M2.1 Interface enumeration + tunnel/physical classification + netlink events
- M2.2 Public IP querying (configurable endpoints, HTTPS, timeouts)
- M2.3 `mw_ip_state` + change detection + IPC events + event log
- M2.4 Geo derivation (owner decides data source first)

**M3: Firewall and kill switch (Linux)**
- M3.1 Firewall backend interface + mock backend
- M3.2 nftables backend: ruleset generator, atomic apply, `--dry-run`, `--dev-revert-after`, `disarm`
- M3.3 Kill switch state machine + unit tests
- M3.4 Wire IP monitor to kill switch; VPN endpoint pinning
- M3.5 Persistence across daemon crash + fail-closed at boot (systemd ordering)
- M3.6 Integration test in a network namespace

**M4: DNS and IPv6**
- M4.1 Local resolver/forwarder (plain DNS first)
- M4.2 System resolver integration (systemd-resolved / NetworkManager / resolv.conf) with restore
- M4.3 DNS leak firewall rules
- M4.4 IPv6 block/allow-in-tunnel
- M4.5 DoT/DoH upstream

**M5: UI shell**
- M5.1 UI app skeleton, daemon connection state, dashboard (read-only)
- M5.2 Kill switch status + pause/panic controls
- M5.3 Event log screen
- M5.4 Settings screen (endpoints, intervals, interfaces to protect)
- M5.5 UI: kill switch settings (arm, expected IP, pinned endpoints, allow LAN, allow IPv6 in tunnel, auto-resume)
- M5.6 UI + daemon: choose which interfaces the kill switch protects
- M5.7 UI: DNS settings (enable the resolver, plain/DoT/DoH upstream, system takeover and restore)
- M5.8 UI: geo source settings (online URL, offline DB, or off)
- M5.9 Settings persistence: config file loaded at startup and rewritten on save
- M5.10 UI: export the event log
- M5.11 Unsafe-moments timeline in the event log

**M6: Profiles and rules**
- M6.1 Profile data model + storage + UI
- M6.2 Rule model + compiler + golden tests
- M6.3 Rules UI
- M6.4 Apply rules to firewall/resolver

**M7: Site history and warnings**
- M7.1 Encrypted history file (libsodium) + unlock flow
- M7.2 PSL domain extraction
- M7.3 Mismatch detection in the resolver (halt) + UI dialog with descriptive message
- M7.4 Allow once / remember / block actions, wipe/export/forget

**M8: Timezone**
- M8.1 TZ backend (Linux timedate1 D-Bus), store/revert original
- M8.2 Global toggle + auto-revert + panic revert
- M8.3 Profile-driven timezone modes
- M8.4 UI: system-wide timezone toggle, display of original vs current timezone, instant revert button, per-profile timezone mode selector (`follow-ip` / `system` / `custom`), per-site timezone setting in the rules screen

**M9: Per-app launcher (Tier 2)**
- M9.1 cgroup v2 launcher + env (`TZ`, `LANG`)
- M9.2 Per-app firewall rules via cgroup match
- M9.3 Optional network namespace mode
- M9.4 UI: Apps screen to add/remove launchable apps, assign a profile to each, launch them, and show which are running and under which profile

**M10: Browser integration (Tier 3)**
- M10.1 Native messaging host (C) + manifests for Firefox/Chromium
- M10.2 Extension: WebRTC policy
- M10.3 Extension: geolocation + timezone + locale overrides
- M10.4 Extension: hostname reporting + interstitial page
- M10.5 Hardened browser profile launcher
- M10.6 Fingerprint consistency (fixed per-profile seed)
- M10.7 UI: browser protection panel (extension status, mode choice, hardened launch)

**M11: Verification and extras**
- M11.1 Leak self-test + kill switch drill (daemon + `steadipiectl selftest`)
- M11.2 UI: Leak test screen with a run button, PASS/FAIL per check, plain-language explanation and fix steps for each failure, and a safe kill switch drill button
- M11.3 Reconnect command + endpoint pinning (daemon) and its settings UI
- M11.4 IP reputation check (optional, off by default) and its settings toggle with the "what will be sent" notice
- M11.5 Panic shortcut / global hotkey helper (separate approval)

**M12: Windows**
- M12.1 Windows build of UI/CUI
- M12.2 WFP firewall backend + persistent boot filters
- M12.3 Windows timezone, named pipe IPC, service
- M12.4 Per-app rules via WFP app-id

**M13: Hardening and release**
- M13.1 Security review pass, threat model update, fuzzing run
- M13.2 Packaging (deb/AppImage/installer), user docs, recovery guide
- M13.3 Final name decision and rename ([§14](#14-naming))

---

## 14. Naming

**"SteadiPie" is the final product name** (chosen by the owner 2026-12-16, task M13.3). The machinery below stays, so any future rename remains a two-variable change:

- Define the product name, binary names, and file paths from **one place**: `include/mw/branding.h` (C macros) and a single CMake variable (`MW_PRODUCT_NAME`, `MW_PRODUCT_SLUG`).
- **Never write the product name as a string literal elsewhere** in code, UI text, socket paths, systemd units, or manifests. Use the macros/variables. Generate files like the systemd unit and native messaging manifests from templates.
- The internal code prefix `mw_` is acceptable and does not need to change with the name.
- M13.3 performed the rename from the temporary name by changing the branding variables, regenerating files, and proving no old-name literals remain in code (`grep` over `src/`, `include/`, `CMakeLists.txt`, `packaging/`, `extension/` sources, `scripts/`, `tests/`). Historical entries in `reports.md` keep the old name.

---

## 15. Open decisions (ask the owner, do not guess)

| # | Decision | Needed by |
|---|---|---|
| D1 | Geo data source (offline database vs online endpoint) and its license | M2.4 |
| D2 | CUI release tag to pin | M0.2 |
| D3 | History key storage (passphrase only vs OS keyring) | M7.1 |
| D4 | Preferred IP-check endpoints / own server | M2.2 |
| D5 | Fuzzing tool (libFuzzer vs AFL) | M1.3 |
| D6 | Final product name — **decided: SteadiPie (2026-12-16)** | M13.3 |

---

## 16. Things the agent must NEVER do

- Skip the confirmation protocol or start the next task without explicit confirmation.
- Spoof the IP address, or add any telemetry/phone-home.
- Run firewall-changing code on the host without the revert timer and the owner's go-ahead.
- Run the UI as root, or put privileged logic in the UI.
- Add a dependency, change the architecture, or deviate from this file without asking.
- Claim code works without running it, or hide a failing test.
- Invent CUI or system API names. Read the docs/headers, or ask.
- Write secrets to logs, or store full URLs in history or logs.
- Deliver a user-facing feature without its UI, unless the report names the exact later task that delivers it.
- Skip adding the report to `reports.md`, or edit or delete earlier entries in it.
- Hardcode the product name.
