# Maskwright (temporary name)

A desktop app that keeps your network identity **consistent and leak-free
around the connection you already have**. It does not spoof your IP address
and it is not a VPN client: it watches your public IP, aligns DNS, IPv6,
WebRTC, timezone, locale and browser behaviour to it, and blocks traffic if
the connection changes or drops unexpectedly (kill switch).

> **The name is temporary and will change before release** (see `AGENTS.md`
> §14). Everything name-derived comes from one place in the build, so the
> rename is a build-variable change, not a hunt through the code.

## Status

- **Linux: built, tested.** Full application: daemon, CUI window, CLI,
  per-app launcher, browser extension + native messaging host.
- **Windows: cross-compiled only.** UI window, WFP firewall backend
  (kill switch + per-app rules), timezone backend and a service with
  named-pipe IPC exist, but were **not yet run on a real Windows machine**.
  See `docs/WINDOWS.md`. There is no full Windows daemon port yet.

## Build (Linux)

Dependencies (Debian/Ubuntu names): a C compiler, CMake ≥ 3.14, libcurl and
OpenSSL 3 development headers, libsodium, libmaxminddb, X11 development
headers:

```
sudo apt install build-essential cmake libcurl4-openssl-dev libssl-dev \
    libsodium-dev libmaxminddb-dev libx11-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
ctest --test-dir build --output-on-failure
```

## Run (from a build tree)

The daemon does the privileged work; the window only talks to it:

```
./build/maskwright-daemon --endpoint https://your-ip-echo.example/ &
./build/maskwright
```

On first run, pick your own IP-check endpoints in Settings → Network (see
`docs/IP_ENDPOINTS.md`) — the app contacts nothing by default. The kill
switch refuses to arm without an expected IP (`--kill-switch --expect-ip`)
and pinned VPN endpoints (`--pin`); the UI exposes the same settings.

## Install / package

```
cmake -S . -B build-pkg -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_BUILD_TYPE=Release
cmake --build build-pkg -j
sudo cmake --install build-pkg          # or: (cd build-pkg && cpack -G DEB)
```

`cpack -G DEB` produces a Debian package (`maskwright` 0.1.0). There is
no AppImage yet (the tooling to build one is not part of the repo).
Installing places the binaries in `/usr/bin` (native host in `/usr/libexec`),
the systemd unit in `/usr/lib/systemd/system` (**not enabled for you** —
enable it deliberately, see “Recovery” below), native-messaging manifests
for Firefox/Chromium, the unpacked browser extension under
`/usr/share/maskwright/extension/`, and these docs under
`/usr/share/doc/maskwright/`.

## Safety first

Firewall work can lock you out of your own machine. The built-in guards:

- `maskwrightctl fw dry-run` prints the ruleset without applying it.
- `maskwrightctl fw apply` **requires** `--dev-revert-after=<seconds>` and
  removes the rules again after that time unless you confirm keeping them.
- `maskwrightctl disarm` removes the kill-switch rules locally at any time
  (needs root). On Windows: `maskwright-win-fw.exe disarm` (elevated).

If anything goes wrong, start with `docs/RECOVERY.md`.

## Documentation

- `docs/RECOVERY.md` — get back online / undo every change the app can make
- `docs/THREAT_MODEL.md` — what it protects against, and honestly what it does not
- `docs/FIREWALL.md`, `docs/DNS.md`, `docs/GEO.md`, `docs/IP_ENDPOINTS.md`
- `docs/BROWSER.md`, `docs/NATIVE_HOST.md`, `docs/LAUNCHER.md`, `docs/HOTKEY.md`
- `docs/LEAKCHECK.md`, `docs/REPUTATION.md`, `docs/WINDOWS.md`
- `AGENTS.md` — the engineering contract for this repo (milestones, rules)

## Privacy

No telemetry, no update checks, no phone-home. The only network requests
are the ones you configure (IP-check endpoints, optional geo lookup,
optional reputation check). Logs and history store hostnames only, never
full URLs; the site history is encrypted at rest.
