# Bug index

One line per bug. This file is editable; `bugReports.md` is append-only and is the record.

Severity: S0 security/lockout, S1 protection gap/crash/data loss, S2 functional, S3 minor, S4 cleanup.
Status: open, triaged-fix, fixed-awaiting-confirmation, confirmed, deferred, wontfix, needs-info.

| Bug     | Sev | Status      | Component                             | Title                                                                                                                                |
| ------- | --- | ----------- | ------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------ |
| BUG-001 | S4  | confirmed   | CMakeLists.txt                        | No TSan/coverage build type; Debug hardcodes ASan+UBSan (fixed in A2)                                                                |
| BUG-002 | S4  | open        | tests/CMakeLists.txt                  | "node not found" message names one skipped test, three are skipped                                                                   |
| BUG-003 | S4  | open        | docs/screenshots/README.md            | Screenshot README says 45 states / 180 images; actual 50 states / 200, omits states                                                  |
| BUG-004 | S4  | open        | help/usage strings                    | Help/usage handling and synopsis text inconsistent across binaries                                                                   |
| BUG-005 | S4  | fixed-awaiting-confirmation | src/daemon/main.c                     | Persisted config keys `dns_enabled` and `ks_enabled` are written but never read                                                      |
| BUG-006 | S4  | triaged-fix | IPC client request ids                | Request ids differ across UI, tests and extension (apps, tz, browser-context)                                                        |
| BUG-007 | S2  | triaged-fix | include/mw/json.h                     | JSON member/string limits too small for kill-switch settings, rules text and status replies                                          |
| BUG-008 | S1  | fixed-awaiting-confirmation | src/common/config.c                   | Config values with newlines inject/corrupt settings.conf; edge whitespace lost                                                       |
| BUG-009 | S3  | fixed-awaiting-confirmation | src/common/config.c                   | mw_config_save leaks temp fd when fsync fails                                                                                        |
| BUG-010 | S3  | fixed-awaiting-confirmation | src/common/config.c                   | Saved config value (<=1024) rejected by loader line buffer                                                                           |
| BUG-011 | S3  | open        | src/common/eventlog.c                 | mw_eventlog_tail returns unterminated final line as complete                                                                         |
| BUG-012 | S4  | fixed-awaiting-confirmation | src/common/log.c                      | Log length handling inconsistent (silent truncate vs refuse 484..511)                                                                |
| BUG-013 | S3  | fixed-awaiting-confirmation | src/common/http.c                     | pin_host leaks slist on setopt failure; curl setopt results ignored                                                                  |
| BUG-014 | S4  | open        | src/common/mem.c                      | Stale libsodium comment (task M7.1 already done)                                                                                     |
| BUG-015 | S0  | confirmed   | src/daemon/ipc_linux.c                | No IPC peer authorization/allow-list; any socket client can send all daemon commands                                                 |
| BUG-016 | S1  | fixed-awaiting-confirmation | src/daemon/main.c                     | Runtime DNS takeover is transactional: failed takeover closes new listener and restores previous listener/settings/takeover; restore failures keep retry state                       |
| BUG-017 | S1  | fixed-awaiting-confirmation | src/daemon/main.c                     | Runtime set-dns updates dns_takeover/firewall flags before saving on success and persists takeover=0 after successful disable; failed disable keeps state/config                    |
| BUG-018 | S1  | fixed-awaiting-confirmation | src/daemon/main.c, src/daemon/ipc_linux.c | IPC uses one absolute monotonic deadline; nonblocking per-client handling serves one request per non-subscriber, polls POLLOUT-only while output is queued (pipelined requests ignored), resets framed-receive state per frame, rejects accepted sockets if the approximate SO_SNDBUF cap cannot be set, rejects extra subscriber input, bounds subscriber output to one expiring frame, and prevents slow/non-reading clients delaying others |
| BUG-019 | S2  | triaged-fix | src/daemon/main.c                     | dns-settings reply embeds raw strings; set-dns quote/backslash breaks JSON and injects fields                                        |
| BUG-020 | S2  | triaged-fix | src/daemon/main.c                     | sync_dns_exempt not called after endpoint/geo/DNS changes; resolver exempt list goes stale                                           |
| BUG-021 | S2  | confirmed   | packaging/systemd/service.in          | Installed daemon socket root:root 0660 with no group/chown; unprivileged UI/CLI cannot connect                                       |
| BUG-022 | S3  | triaged-fix | CMakeLists.txt                        | configure_file for background.js.in lacks @ONLY; JS template literals expanded to empty                                              |
| BUG-023 | S3  | confirmed   | src/daemon/ipc_linux.c                | mw_ipc_server_open binds before chmod, leaks socket path on failure, lstat/unlink/bind TOCTOU                                        |
| BUG-024 | S3  | confirmed   | src/native_host/main.c                | Native host forwards arbitrary cmd from extension without allow-list                                                                 |
| BUG-025 | S3  | fixed-awaiting-confirmation | src/daemon/main.c                     | All reply builders (status, ok, reputation, kill-switch, reconnect and reputation settings) send structured errors on truncation/failure |
| BUG-026 | S4  | triaged-fix | src/ui/daemon_client.c                | history_call skips wiping hex-encoded passphrase on snprintf failure path                                                            |
| BUG-027 | S4  | triaged-fix | src/ui/daemon_client.c                | UI IPC readers ignore snprintf truncation and can keep partial state from failed replies                                             |
| BUG-028 | S1  | triaged-fix | src/daemon/main.c                     | Failed kill-switch disable ignored: replies ok, reports disabled and rejects controls while blocking rules stay installed            |
| BUG-029 | S2  | triaged-fix | src/daemon/main.c                     | Saving kill-switch settings while armed resets to init, installs blocking rules until next check; failed init half-resets controller |
| BUG-030 | S2  | triaged-fix | src/daemon/main.c                     | Saved config overrides explicit kill-switch CLI flags despite "flag always wins"                                                     |
| BUG-031 | S3  | triaged-fix | src/daemon/main.c                     | Invalid dns_mode goto done skips loading reconnect config                                                                            |
| BUG-032 | S3  | fixed-awaiting-confirmation | src/daemon/main.c                     | Config numeric keys dns_mode and ks_* accept trailing junk                                                                           |
| BUG-033 | S2  | fixed-awaiting-confirmation | src/daemon/main.c                     | Product-wide /run/<slug> is safely created/validated (symlink/owner/mode checks) so manual starts work; /run/<slug>/daemon.lock is acquired with O_NOFOLLOW/regular-file checks before DNS/firewall/timezone/rules/socket effects; any duplicate --socket exits without side effects and cleans up |
| BUG-034 | S1  | fixed-awaiting-confirmation | src/daemon/main.c                     | `reply_sites` writes one byte past stack chunk at page boundary; ASan/UBSan abort daemon                                             |
| BUG-035 | S2  | triaged-fix | src/daemon/main.c                     | Removing/replacing a referenced profile succeeds, leaving dangling rules/apps                                                        |
| BUG-036 | S2  | triaged-fix | src/daemon/main.c                     | Empty `site-action` mode 0 without mismatch fills allow-once slots                                                                   |
| BUG-037 | S2  | triaged-fix | src/daemon/main.c, src/core/history.c | History mutations before save leave memory and disk inconsistent on save failure                                                     |
| BUG-038 | S3  | triaged-fix | src/daemon/main.c                     | `site_visit_exempt` omits configured reputation source hosts unlike resolver                                                         |
| BUG-039 | S4  | triaged-fix | src/daemon/main.c                     | `decode_passphrase` accepts DEL/high bytes and leaves partial passphrase on stack on error                                           |
| BUG-040 | S2  | triaged-fix | src/daemon/main.c, src/core/history.c | `reply_mismatch` leaves IP fields unescaped, producing invalid JSON                                                                  |
| BUG-041 | S1  | fixed-awaiting-confirmation | src/net/resolvconf.c, src/net/nm.c    | Failed resolv.conf/NM drop-in write restores the captured original and keeps backup/retry state if rollback cannot finish; no truncated file or lost backup                     |
| BUG-042 | S1  | fixed-awaiting-confirmation | src/net/resolved.c                    | At capacity, unknown links are left untouched and untracked; changed counts only include modified links and every modification is reverted |
| BUG-043 | S2  | triaged-fix | src/net/dns.c                         | DoH upstream reply skips size/QR/opcode/transaction-ID validation and is forwarded                                                   |
| BUG-044 | S2  | triaged-fix | src/net/dns.c, src/net/dnsquery.c     | DNS readiness timeouts reset per wait; slow upstream blocks daemon past ~2 s/unbounded                                               |
| BUG-045 | S3  | triaged-fix | src/net/netmon_linux.c                | IPv6 scan ignores flags, treating tentative/DADFAILED/deprecated addresses as public                                                 |
| BUG-046 | S2  | triaged-fix | src/fw/nft_rules.c                    | Exception accepts emitted after blanket drops; IPv6 pins, allow-LAN IPv6 and DNS-takeover pins are blocked                           |
| BUG-047 | S2  | triaged-fix | src/core/killswitch.c                 | Re-pausing can shorten the existing pause deadline despite "pausing again extends it"                                                |
| BUG-048 | S3  | fixed-awaiting-confirmation | src/core/rules.c                      | `mw_rules_save` leaks temp-file fd when write/fchmod/fsync fails                                                                     |
| BUG-049 | S2  | triaged-fix | src/core/ksctl.c                      | Failed user-rules apply loses installed-table state; clearing all rules leaves stale firewall table                                  |
| BUG-050 | S1  | triaged-fix | src/cli/main.c                        | `fw apply --dev-revert-after` ignores failed clear and reports "rules removed" with exit 0                                           |
| BUG-051 | S3  | triaged-fix | src/fw/fw_nft.c                       | `nft_armed` quiet probe leaves nft stdout attached; `fw status` dumps the ruleset                                                    |

| BUG-052 | S3 | fixed-awaiting-confirmation | src/core/profile.c, src/core/apps.c, src/core/history.c | Atomic-save helpers for profiles/apps/history leak temp fd on write/fchmod/fsync failure |
| BUG-053 | S2 | triaged-fix | src/core/tz.c, src/net/tz_linux.c | Timezone capture/restore and Linux set accept unvalidated ids; invalid original can fail to restore |
| BUG-054 | S2 | triaged-fix | src/core/rules.c, src/launcher | `app` match rules parsed, saved and shown but never enforced |
| BUG-055 | S3 | triaged-fix | src/net/reputation.c | IPFighter score parser overflows on long digit runs and accepts wrapped score |
| BUG-056 | S3 | triaged-fix | src/launcher/main.c | `mkdir_p` accepts a non-directory or loose-mode path as the browser profile directory |
| BUG-057 | S3 | triaged-fix | src/launcher/main.c | `join_cgroup` ignores write/close failures and launches ungrouped without a warning |
| BUG-058 | S3 | triaged-fix | src/launcher/main.c | `waitpid` failure is turned into exit status 0 |
| BUG-059 | S3 | triaged-fix | src/hotkey/main.c | Panic request sent on every auto-repeat KeyPress while the combo is held |
| BUG-060 | S3 | triaged-fix | src/ui/page_eventlog.c | Event log page keeps first 24 lines of daemon tail, silently dropping newest events |
| BUG-061 | S4 | triaged-fix | src/ui/main.c | `MW_UI_WINDOW_SIZE` remains active in release builds despite baseline saying it is NDEBUG-compiled-out |
| BUG-062 | S4 | triaged-fix | src/ui/demo.c | `fill_profiles` writes second profile without `count < 2` guard unlike `fill_rules`/`fill_apps` |
| BUG-063 | S2 | triaged-fix | extension/overrides.js | `Date()` call form throws TypeError after timezone override (`FakeDate` is a class) |
| BUG-064 | S2 | triaged-fix | extension/overrides.js | `toLocale*String` overrides explicit `timeZone`; `toLocaleString` drops the time component |
| BUG-065 | S1 | triaged-fix | extension/manifest.firefox.json.in | Firefox manifest lacks nativeMessaging/declarativeNetRequest/host permissions; native path and Accept-Language rule never engage on Firefox |
| BUG-066 | S2 | triaged-fix | extension/background.js.in | Browser mode off (and hardened-only) still installs the Accept-Language rule; rule persists after switching off |
| BUG-067 | S3 | triaged-fix | extension/background.js.in | WebRTC policy mode cached at load; toggling browser mode while running does not re-apply until restart |
| BUG-068 | S3 | triaged-fix | extension/content.js, extension/interstitial.js | Callback-style `sendMessage` fallback delivers visit/context/site-action twice |
| BUG-069 | S3 | triaged-fix | extension/background.js.in | `fetchNative` has no timeout; silent native host leaves request pending indefinitely |
| BUG-070 | S3 | triaged-fix | extension/background.js.in | Concurrent Accept-Language installs race on rule-id allocation; losing host's rule missing until next visit |
| BUG-071 | S4 | open | extension/interstitial.html, extension/*.js | Extension sources hardcode SteadiPie/steadipie literals instead of branding variables |
| BUG-072 | S4 | open | extension/README.md | Permission table omits nativeMessaging; "no live-browser test yet" claim stale |
| BUG-073 | S1 | confirmed                   | packaging/systemd/service.in | Generated unit loses `${MW_DAEMON_ARGS}`; packaged daemon crash-loops and can never start |
| BUG-074 | S1 | confirmed                   | packaging/systemd/service.in | Unit sandbox blocks state and /etc DNS-takeover writes; nothing creates /var/lib/<slug> |
| BUG-075 | S2 | confirmed                   | CMakeLists.txt (CPack) | .deb declares no Depends; binaries do not launch on a clean system |
| BUG-076 | S2 | triaged-fix | packaging/native-messaging/chromium.json.in | Installed Chromium native manifest carries placeholder aaaa origin no extension can match |
| BUG-077 | S3 | triaged-fix | packaging (install rules) | No .desktop entry or icon installed; GUI not launchable from any menu |
| BUG-078 | S3 | triaged-fix | CMakeLists.txt (install rules) | Chromium native manifest installed only for Google Chrome; RECOVERY mislabels the path |
| BUG-079 | S4 | open | scripts/ui_shots.sh | Hardcodes the steadipie slug instead of the branding variable |
| BUG-080 | S4 | triaged-fix | packaging (install rules) | No logrotate for the append-only daemon event log |
| BUG-081 | S1 | triaged-fix | src/win/main.c | GUI call_service parses reply after freeing connection buffer (use-after-free) |
| BUG-082 | S1 | triaged-fix | src/win/fw_main.c | fw apply --dev-revert-after reverter ignores clear failures and reports rules removed; persistent filters survive |
| BUG-083 | S2 | triaged-fix | src/daemon/ipc_win32.c, src/win/svc_main.c | IPC timeouts reset per chunk; trickling client stalls service loop and timezone restore on stop is skipped |
| BUG-084 | S3 | deferred | src/win/fw_main.c, src/fw/fw_wfp.c | Documented 32-app-rule maximum neither renders (8192 buffer) nor applies (127 filter slots) |
| BUG-085 | S3 | triaged-fix | src/daemon/ipc_win32.c | mw_ipc_server_close frees server/OVERLAPPED without waiting for canceled pending connect |
| BUG-086 | S2 | open | tests/test_rules.c | Test pins NULL-args -> ALLOW (fail-open); first-match ordering untested |
| BUG-087 | S2 | open | tests/test_reconnect.c | Disabled reconnect execution unpinned; 15s timeout/kill branch uncovered |
| BUG-088 | S2 | open | tests/test_http.c, tests/test_dns.c | Successful HTTP/TLS, DoH/DoT query, mw_dns_query paths never exercised |
| BUG-089 | S2 | open | tests/test_fw.c, test_nft_rules.c, test_daemon_controls.c | Firewall verified only via mock echo, substring checks, exit-code fake nft |
| BUG-090 | S2 | open | tests/test_*_ui.c | UI tests forge daemon state by hand; dashboard/killswitch tests never draw |
| BUG-091 | S2 | open | tests/test_extension_*.js | JS stubs discard onDisconnect; async host-death path cannot fail suite |
| BUG-092 | S2 | deferred | tests/test_win_svc.c, test_wfp_rules.c | Windows tests pass without privileged paths (either-outcome tz, string-only WFP) |
| BUG-093 | S2 | open | tests/integration/killswitch.sh, tests/lab/lab.sh | Integration/lab always-skip on normal host; skips indistinguishable from passes |
| BUG-094 | S3 | open | tests/test_leakcheck.c et al. | Core-logic branch gaps (leakcheck, reputation, history, config, mem, json, tz, psl) |
| BUG-095 | S3 | open | tests/test_daemon_controls.c et al. | Live-path gaps (site-visit known-IP, netlink events, resolved routes, netns, hotkey grab) |
| BUG-096 | S3 | open | tests/test_*.c (paths/sleeps) | Flaky synchronization: fixed paths, unasserted startup polls, sleep margins |
| BUG-097 | S3 | open | tests/test_*_ui.c, test_extension_*.js | UI/JS stub forgiveness (click-miss, forged dirty, render-only, stub semantics) |
| BUG-098 | S3 | open | tests/fuzz_ipc_recv.c | Fuzz harness silently no-ops on setup failure; single-frame only |
| BUG-099 | S4 | open | tests/test_*.c (assorted) | Weak/tautological assertion sweep (echo checks, magic constants) |
| BUG-100 | S4 | open | tests/lab/, tests/integration/ | Lab helper robustness (stale pids, swallowing servers, truncation races) |
| BUG-101 | S3 | open | docs/FIREWALL.md, LEAKCHECK.md, NATIVE_HOST.md, HOTKEY.md, README.md | Docs still describe pre-M13.2 world (not installed yet, no extension yet, quickstart w/o --kill-switch) |
| BUG-102 | S3 | open | docs/THREAT_MODEL.md | Threat model overstates guarantees (peer checked, tz validation, stub framing, Date residual) |
| BUG-103 | S3 | open | docs/DNS.md, FIREWALL.md | Milestone-future tense for shipped M4.x work; DoH validation claim contradicted by BUG-043 |
| BUG-104 | S2 | confirmed | src/daemon/main.c (load_users) | users.conf accepted without ownership/mode check; must be root-owned and not group/world-writable or be refused |
| BUG-105 | S3 | confirmed | src/daemon/main.c (handle_conn) | IPC rejection log lines are not rate-limited |
| BUG-106 | S3 | confirmed                   | packaging/systemd (Batch B postinst) | Allow-list read once at startup; Batch B postinst must restart service after adding a user |
| BUG-107 | S3 | open | src/daemon/main.c (file creation) | Files created under Group=<slug>: verify settings/history/logs/DNS backups are not accidentally group-readable |
| BUG-108 | S2 | open | src/daemon/ipc_win32.c, src/win/svc_main.c | Windows peer-check half of BUG-015 (pipe token/SID authorization) |
| BUG-109 | S2 | open | packaging/systemd/service.in | Follow-up after Batch C (BUG-018): remove socket group gate, open socket with uid checks only |
| BUG-110 | S1 | confirmed | packaging/systemd/service.in, src/daemon/ipc_linux.c | Group-writable runtime dir + path chmod let socket-group member replace daemon socket (Batch A review; fixed in rework 1) |
| BUG-111 | S2 | confirmed                   | packaging/debian/postinst.in | postinst restarts without daemon-reload, upgraded packages keep old unit (Batch B review) |
| BUG-112 | S2 | confirmed | packaging/systemd/service.in | ProtectSystem=full adopted by owner decision 2026-12-17 (Batch B rework 1; strict+paths rejected: per-path binds cannot cover creating resolv.conf backup sibling) |
| BUG-113 | S3 | confirmed                   | tests/test_packaging.py | Packaging test checked text/comments only, never the actual .deb (Batch B review) |
| BUG-114 | S3 | confirmed | CMakeLists.txt (CPack) | .deb Maintainer lacked <email> (Batch B review; SteadiPie contributors <MB-PieSec@gmail.com> adopted by owner 2026-12-17) |
| BUG-115 | S3 | confirmed                   | tests/test_daemon_controls.c | Peer-auth rejection log read raced daemon flush (flake, Batch B review) |
| BUG-116 | S3 | confirmed | tests/test_packaging.py | Deb inspection could skip or accept stale .deb when cpack failed (Batch B rework review; fixed in rework 2) |
| BUG-117 | S4 | confirmed | tests/test_packaging.py | Reload-order check substring-based; packaged postinst content unchecked (Batch B rework review; fixed in rework 2) |

Open S0: 0. Open S1: 12. Open S2: 32. Open S3: 36. Open S4: 18. (Unresolved = open + triaged-fix + deferred + fixed-awaiting-confirmation.)
