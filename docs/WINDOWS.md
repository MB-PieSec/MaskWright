# Windows build (M12.1)

Status: **smoke-test window only.** `maskwright-win.exe` proves CUI builds
and opens a window on Windows. The full application (daemon, firewall,
IPC) is not ported yet — that is M12.2 (WFP firewall), M12.3 (timezone,
named-pipe IPC, service) and M12.4 (per-app rules).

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
console window). On Linux the same tree configures and builds exactly as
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

- No daemon, no IPC (named pipes come in M12.3), no firewall (WFP in
  M12.2), no timezone backend (M12.3).
- The Linux build is unchanged and remains the only fully tested one;
  the cross-build was verified with MinGW-w64 GCC 13 under Wine, not on
  a native Windows machine or MSVC.
