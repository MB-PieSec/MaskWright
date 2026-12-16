# Bug index

One line per bug. This file is editable; `bugReports.md` is append-only and is the record.

Severity: S0 security/lockout, S1 protection gap/crash/data loss, S2 functional, S3 minor, S4 cleanup.
Status: open, triaged-fix, fixed-awaiting-confirmation, confirmed, deferred, wontfix, needs-info.

| Bug | Sev | Status | Component | Title |
| --- | --- | --- | --- | --- |
| BUG-001 | S4 | confirmed | CMakeLists.txt | No TSan/coverage build type; Debug hardcodes ASan+UBSan (fixed in A2) |
| BUG-002 | S4 | open | tests/CMakeLists.txt | "node not found" message names one skipped test, three are skipped |

Open S0: 0. Open S1: 0.
