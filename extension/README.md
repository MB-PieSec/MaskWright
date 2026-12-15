# Browser extension

The extension is the Tier 3 half of the product: policy and overrides that
only a browser can apply. It talks to the daemon **only** through the
native messaging host (`maskwright-native-host`, M10.1) — never to the
network directly, and never through a local HTTP endpoint.

Builds are generated from the `*.json.in` templates (product name and ids
come from CMake variables, not literals) into both
`<build>/extension/{chromium,firefox}/` and the gitignored
`extension/{chromium,firefox}/` folders in the source tree — re-run CMake
configure after changing a template. Load one of those *subfolders*
unpacked (not the `extension/` folder itself: it holds templates, no
`manifest.json`): Chromium/Brave `chrome://extensions` → Developer mode →
Load unpacked → pick `extension/chromium` (or the build-dir copy);
Firefox: `about:debugging` → This Firefox → Load Temporary Add-on → pick
`extension/firefox/manifest.json`.

## What it asks for, and why

| Permission | Why | Since |
|---|---|---|
| `privacy` | Required to read/write `privacy.network.webRTCIPHandlingPolicy`. Nothing else in the privacy API is touched. | M10.2 |
| Host access to all sites (`<all_urls>`) | The `document_start` content script must run on every site to fetch that site's browser context and inject overrides before page scripts. It reads only `location.hostname` and injects nothing when the daemon has no context for the host. | M10.3 |

M10.4 (hostname reporting + interstitial, below) needed **no new
permission**: reporting rides on the existing host access and the
content script's hostname, and the interstitial redirect uses
`tabs.update` on the sender's own tab id.

`overrides.js` is a web-accessible resource so the content script can load
it into the page; the file contains no secrets or user data, just the
override code.

## WebRTC policy (M10.2)

On load/install/startup the background script sets
`webRTCIPHandlingPolicy` to `disable_non_proxied_udp`: the most private
mode that does not break WebRTC outright. Sites then see no local/private
ICE candidates; media that needs a public path goes through the proxy/TURN
path the browser is configured with. `proxy_only` is more restrictive but
breaks peer connections without TURN-over-TCP, so it is not forced.

Verified against MDN's `privacy.network` page and Chromium's privacy API
documentation (same enum and setting-object shape in both). If another
extension or an enterprise policy controls the setting, the script logs a
warning to the extension console and leaves it alone; the daemon's leak
self-test (M11.1) checks the actual ICE candidates afterwards.

## Geolocation, timezone, locale overrides (M10.3)

For each page, the content script asks the background script for the
host's *browser context* from the daemon (via the native host,
`browser-context`): the profile a matching site rule names — or the
profile matching the current IP — plus that profile's timezone mode
resolved (custom zone, geo-derived zone for `follow-ip`, none for
`system`), its locale, and city-level coordinates from the geo lookup
with a small deterministic per-profile jitter. Delivery into the page's
main world differs per browser: Chromium/Brave declare
`overrides-main.js` as a MAIN-world content script (browser-injected
extension scripts bypass page CSP) and the isolated content script hands
it the config via a `mz:cfg` window event; Firefox uses the content
script to inject `overrides.js` as a `<script>` element, which page CSP
can block. The overrides themselves:

- `navigator.geolocation` returns the approximate fix (accuracy 5 km);
  the Permissions API reports geolocation as granted.
- `Date`/`Date.now()` are shifted to the target zone's wall time and
  `Intl.DateTimeFormat` defaults to the target zone.
- `navigator.language(s)` and Intl defaults follow the profile locale
  (`de_DE.UTF-8` → `de-DE`).

## Hostname reporting + interstitial (M10.4)

At `document_start` the content script first reports the hostname to the
daemon (`site-visit`, via background → native host). The daemon applies
the same judgement as its DNS resolver (site memory M7.3): locked
history, unknown current IP, an exempt endpoint host, or a site allowed
once all pass silently; a new site is remembered with the current IP; a
site remembered on a different IP answers *blocked* with the mismatch
details. On blocked, the background redirects the tab to
`interstitial.html`, which shows the site, the remembered and current
address (with region when known), why it matters, and four actions —
**Go back**, **Allow once**, **Allow and remember this IP**, **Block this
site** — wired to the daemon's existing `site-action` command, which
only ever acts on the newest blocked site. The daemon receives hostnames
only, never URLs; the original URL exists only as a transient parameter
of the interstitial tab so Allow can return you to the page.

## Limits

- No live-browser test yet: script logic is covered by
  `tests/test_extension_webrtc.js` and `tests/test_extension_context.js`
  (stubbed APIs under Node). First real load test happens with a browser
  installed (noted as gaps in the M10.2/M10.3 reports).
- The setting is per browser profile and resettable outside the extension.
- The config arrives after an async daemon round-trip, so a very fast
  page may observe real values briefly on first load. On Firefox a
  locked-down page CSP can block the `<script>` injection entirely
  (real values then show; observed live on example.com in Brave before
  the Chromium MAIN-world path existed).
- The interstitial redirect is best-effort at the extension layer: the
  page load races the daemon round-trip. The hard halt remains the
  daemon DNS resolver's REFUSED (M7.3) when system DNS points at it;
  the interstitial covers setups where DNS enforcement is off or a
  name was cached. It also only sees main-frame navigations.
- Timezone spoofing virtualizes `Date`: local getters,
  `getTimezoneOffset`, and the `toString`/`toLocale*` family are computed
  in the target zone from the real instant, so no system-zone label
  (e.g. `GMT+0330 (Iran Standard Time)`) leaks. Residuals: `set*()` date
  methods keep system-zone semantics, and a subclassed `Date` is
  detectable by fingerprinting that looks for overrides (F17 — documented,
  not promised away). The hardened-profile launcher (M10.5) avoids the
  JS layer entirely by running the browser with the profile's `TZ`.
- The `Accept-Language` header is **not** changed by M10.3 (that needs
  `declarativeNetRequest` rules; consistency of the header is part of
  fingerprint consistency, M10.6).
- Coordinates require a geo source with coordinates (M2.4 settings); with
  none configured, nothing is spoofed rather than guessing.
