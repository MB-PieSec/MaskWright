# Windows build (M12.1-M12.2)

Status: **smoke-test window plus the WFP firewall backend.** `maskwright-win.exe`
proves CUI builds and opens a window on Windows; `maskwright-win-fw.exe` drives
the WFP backend (M12.2). The full application (daemon, IPC, timezone) is not
ported yet — that is M12.3, and M12.4 adds per-app rules.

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
console window), `build-win/maskwright-win-fw.exe` (console firewall tool) and
`build-win/maskwright-win-test-wfp.exe` (portable ruleset test, linkable and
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

- No daemon, no IPC, no timezone backend, no Windows UI controls yet; those
  come with M12.3 once the named-pipe IPC exists.
- WFP translation is compile-checked only on this Linux host; run it under
  `--dev-revert-after` on real Windows before relying on it.
- The Linux build is unchanged and remains the only fully tested one;
  the cross-build was verified with MinGW-w64 GCC 13 under Wine, not on
  a native Windows machine or MSVC.
