# Bug index

One line per bug. This file is editable; `bugReports.md` is append-only and is the record.

Severity: S0 security/lockout, S1 protection gap/crash/data loss, S2 functional, S3 minor, S4 cleanup.
Status: open, triaged-fix, fixed-awaiting-confirmation, confirmed, deferred, wontfix, needs-info.

| Bug | Sev | Status | Component | Title |
| --- | --- | --- | --- | --- |
| BUG-001 | S4 | confirmed | CMakeLists.txt | No TSan/coverage build type; Debug hardcodes ASan+UBSan (fixed in A2) |
| BUG-002 | S4 | open | tests/CMakeLists.txt | "node not found" message names one skipped test, three are skipped |
| BUG-003 | S4 | open | docs/screenshots/README.md | Screenshot README says 45 states / 180 images; actual 50 states / 200, omits states |
| BUG-004 | S4 | open | help/usage strings | Help/usage handling and synopsis text inconsistent across binaries |
| BUG-005 | S4 | open | src/daemon/main.c | Persisted config keys `dns_enabled` and `ks_enabled` are written but never read |
| BUG-006 | S4 | open | IPC client request ids | Request ids differ across UI, tests and extension (apps, tz, browser-context) |
| BUG-007 | S2 | open | include/mw/json.h | JSON member/string limits too small for kill-switch settings, rules text and status replies |
| BUG-008 | S1 | open | src/common/config.c | Config values with newlines inject/corrupt settings.conf; edge whitespace lost |
| BUG-009 | S3 | open | src/common/config.c | mw_config_save leaks temp fd when fsync fails |
| BUG-010 | S3 | open | src/common/config.c | Saved config value (<=1024) rejected by loader line buffer |
| BUG-011 | S3 | open | src/common/eventlog.c | mw_eventlog_tail returns unterminated final line as complete |
| BUG-012 | S4 | open | src/common/log.c | Log length handling inconsistent (silent truncate vs refuse 484..511) |
| BUG-013 | S3 | open | src/common/http.c | pin_host leaks slist on setopt failure; curl setopt results ignored |
| BUG-014 | S4 | open | src/common/mem.c | Stale libsodium comment (task M7.1 already done) |

Open S0: 0. Open S1: 1. Open S2: 1. Open S3: 4. Open S4: 7.
