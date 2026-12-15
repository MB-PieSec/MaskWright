# Browser modes (Tier 3)

Three ways to run a browser under a profile; they combine:

```
maskwright-run [--browser firefox|chromium] [--browser-root PATH] <profile> -- [extra browser args...]
```

| Mode | What it does | Task |
|---|---|---|
| Extension | WebRTC policy, geolocation/timezone/locale overrides, hostname reporting + interstitial, via the native host | M10.1–M10.4 |
| Hardened profile | Dedicated per-profile browser directory with preset prefs/flags, launched through the Tier 2 launcher (profile `TZ`/`LANG`, cgroup group, optional netns) | M10.5 |
| Both | Hardened launch with the extension loaded in that profile | your choice |

## Hardened profile launch (M10.5)

```
maskwright-run --browser firefox berlin
maskwright-run --browser chromium berlin -- --new-window https://example.com
```

- Dedicated directory `$XDG_DATA_HOME/<slug>/browsers/<profile>/<kind>/`
  (fallback `~/.local/share/...`, override with `--browser-root`), mode
  0700. A profile name containing `/` cannot have one (refused loudly).
- **Firefox:** launched with `-profile <dir>`; `<dir>/user.js` is
  rewritten on every launch with `intl.accept_languages` from the
  profile locale, tracking protection on, and ICE host-candidate hiding.
- **Chromium** (chromium/chromium-browser/google-chrome/brave):
  `--user-data-dir=<dir>` plus `--lang=<locale>` when set. No preference
  file is edited — Chromium's Preferences JSON is version-brittle and
  locked while running; WebRTC policy in hardened mode comes from the
  extension (or the browser's own settings).
- Extra args after `--` go to the browser untouched. The browser binary
  is found on `PATH`; if none is found the launcher exits 127.
- Preset or directory failures refuse the launch (exit 1) rather than
  silently launching unhardened.

## Conflicts to know about

- **`privacy.resistFingerprinting` forces UTC** in Firefox. Enabling it
  would defeat timezone alignment, so the hardened launch never sets it.
  If you enable it by hand, expect the extension's timezone override and
  the browser's own clock to fight; the leak self-test (M11.1) will flag
  the mismatch.
- Extension overrides and hardened prefs are complementary, not
  redundant: prefs cover startup/behaviour settings, the extension
  covers per-page JS-visible signals (geolocation, `Date`, language).
- Launching the *same* dedicated directory with a second instance while
  one is running can corrupt the profile (browser's own locking);
  Chromium's `--user-data-dir` and Firefox's `-profile` are single-instance
  by design. Use one window per profile, or the browser's new-window
  flags.

## Honest limits

- Preset pref names are from documented Firefox/Chromium surface and a
  pref a given version ignores is harmless, but **no live hardened launch
  was tested by the developer** (no browser on the dev host; covered by
  fake-binary tests). First live run is user verification.
- Whether Firefox/Chromium honour the launcher's `TZ` env for their
  internal clock is browser/version behaviour, unverified live. The
  extension overrides are the reliable layer for page-visible time.
- A dedicated profile directory accumulates its own history/cookies per
  profile — that is the point (identity separation), and also means
  "wipe this identity" = delete that directory.
- The in-app browser-protection panel (status, mode choice, one-click
  hardened launch) is M10.7.
