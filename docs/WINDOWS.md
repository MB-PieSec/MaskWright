# Windows build (M12.1-M12.3)

Status: **CUI window, WFP firewall backend, and the service with named-pipe
IPC and the timezone backend.** `maskwright-win.exe` shows the service state
and the timezone controls; `maskwright-win-fw.exe` drives the WFP backend
(M12.2); `maskwright-win-svc.exe` is the Windows service (M12.3). The full
Linux application (IP monitor, profiles, full daemon) is not ported yet —
M12.4 adds per-app rules.

## WFP firewall (M12.2)

The backend (`mw_win_fw`, `src/fw/fw_wfp.c`) owns one persistent WFP provider,
sublayer and deterministic filter set. A ruleset is parsed from the same
line-based text grammar as `include/mw/wfp_rules.h`: `block` (required), then
`allow loopback`, optional `allow lan`, `allow IP:PORT`, `allow-if ALIAS`.
One transaction replaces the previous filters. Every object is persistent, so
BFE restores the last applied ruleset at boot before the network is up.

Because there is no Windows daemon yet, the safety controls mirror
`maskwrightctl fw` in a standalone elevated console tool:

```
maskwright-win-fw.exe dry-run [--allow-lan] [--pin IP:PORT] [--allow-interface NAME]
maskwright-win-fw.exe apply [same] --dev-revert-after=<seconds>
maskwright-win-fw.exe status
maskwright-win-fw.exe disarm
```

`apply` refuses to run without `--dev-revert-after`, spawns a detached reverter
that removes the rules after N seconds unless the operator types `keep`, and
`disarm` removes them locally at any time (elevated, no daemon). Recovery from
a persistent ruleset is `maskwright-win-fw.exe disarm` in an elevated prompt.

The WFP calls were cross-compiled with MinGW-w64; the ruleset render/parse
logic is unit-tested and also run under Wine. The WFP API itself was **not**
executed on Windows or Wine in M12.2 — verify `dry-run` first, then `apply`
with `--dev-revert-after`, on a real Windows machine.

## Named-pipe IPC, timezone and service (M12.3)

The IPC library (`mw_ipc_*`, `src/daemon/ipc_win32.c`) keeps the same 6-byte
version+length framing and 64 KiB body cap as the Unix-socket version. The
default endpoint is `\\.\pipe\<slug>-daemon`. The pipe is created first-instance
only, with a protected DACL: System and Administrators get full control,
interactive local users get read/write, and remote clients are rejected
(`PIPE_REJECT_REMOTE_CLIENTS`). The server reads the client process id
(`GetNamedPipeClientProcessId`); there are no uid/gid on Windows, so those
fields stay -1.

The timezone backend (`mw_tz_backend_win32`, `src/net/tz_win32.c`) uses
Windows time-zone key names (for example `Central Standard Time`), **not**
IANA ids. It reads the active zone with `GetDynamicTimeZoneInformation`,
validates an id by opening its key under
`HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Time Zones`, and sets a
zone from that key's `TZI`/`Std`/`Dlt` values via
`SetDynamicTimeZoneInformation` (with `SeTimeZonePrivilege` enabled for the
call). Only the reported zone changes — the clock and NTP are never touched.
The shared state logic (`src/core/tz.c`) is unchanged: the original zone is
captured before the first change and restored explicitly or when the service
stops.

The service (`maskwright-win-svc.exe`, `src/win/svc_main.c`) owns the pipe
and the in-memory timezone state. From an elevated prompt:

```
maskwright-win-svc.exe install
maskwright-win-svc.exe start | stop | status
maskwright-win-svc.exe uninstall
```

It registers as an auto-start service running as LocalSystem named with the
product slug, serves `status`, `tz-status`, `tz-set` and `tz-restore` over
the pipe, and restores the original timezone on stop/shutdown. Launched
directly it prints that it must be started by the service manager. The
Windows window (`maskwright-win.exe`) shows the unreachable state in red
when the service is not running, and otherwise the original/current/applied
zone with Set zone / Restore original / Refresh controls.

Verified here: the pipe round-trip and timezone validation run under Wine
(`maskwright-win-test-svc.exe`, exit 0), and the window's unreachable state
renders under Wine. The SCM install/start/stop path and a real
`SetDynamicTimeZoneInformation` were **not** executed on a Windows machine —
verify them elevated on real Windows (see the owner steps in the M12.3
report).

## Cross-build from Linux (MinGW-w64)

Install the toolchain once:

```
sudo apt install gcc-mingw-w64-x86-64
```

Then:

```
cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86_64.toolchain.cmake
cmake --build build-win
```

This produces `build-win/maskwright-win.exe` (a GUI subsystem binary; no
console window), `build-win/maskwright-win-fw.exe` (console firewall tool),
`build-win/maskwright-win-svc.exe` (service host/manager),
`build-win/maskwright-win-test-wfp.exe` and
`build-win/maskwright-win-test-svc.exe` (portable tests, linkable and
runnable under Wine). On Linux the same tree configures and builds exactly as
before — the Windows guards in `CMakeLists.txt` only skip the Linux-only
targets (daemon, CLI, launcher, hotkey helper, tests) when the target
system is Windows.

To run it without a Windows machine, Wine works:

```
CUI_SCREENSHOT=win-hello.png CUI_SCREENSHOT_FRAMES=180 wine build-win/maskwright-win.exe
```

## Native Windows build

Any CUI-supported generator works (README: MSVC and MinGW are tested
upstream). Open the folder in Visual Studio, or with MinGW on PATH run the
same two cmake commands without the toolchain file. The `-win` target is
created whenever `WIN32` is true.

## What is deliberately not there yet

- No full daemon port: the service currently serves only `status` and the
  timezone commands. IP monitoring, profiles, history and the rest of the
  Linux daemon surface have no Windows milestone task yet (M12.4 is per-app
  rules); the kill switch on Windows is still driven by the standalone
  `maskwright-win-fw.exe` tool from M12.2.
- No Windows UI beyond the service/timezone window; the full framed UI
  stays Linux-only until the daemon port above exists.
- WFP translation is compile-checked only on this Linux host; run it under
  `--dev-revert-after` on real Windows before relying on it.
- The Linux build is unchanged and remains the only fully tested one;
  the cross-build was verified with MinGW-w64 GCC 13 under Wine, not on
  a native Windows machine or MSVC.
