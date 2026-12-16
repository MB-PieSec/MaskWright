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

Open S0: 0. Open S1: 0.
