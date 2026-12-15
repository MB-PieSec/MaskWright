# Browser extension

The extension is the Tier 3 half of the product: policy and overrides that
only a browser can apply. It talks to the daemon **only** through the
native messaging host (`maskwright-native-host`, M10.1) — never to the
network directly, and never through a local HTTP endpoint.

Builds are generated into `<build>/extension/{chromium,firefox}/` from the
`*.json.in` templates (product name and ids come from CMake variables, not
literals). Load the folder unpacked (`chrome://extensions` → Developer
mode → Load unpacked; Firefox: `about:debugging` → This Firefox → Load
Temporary Add-on → pick `manifest.json`).

## What it asks for, and why

| Permission | Why | Since |
|---|---|---|
| `privacy` | Required to read/write `privacy.network.webRTCIPHandlingPolicy`. Nothing else in the privacy API is touched. | M10.2 |

That is the whole list so far. Later tasks add permissions as their
features land, each explained here in the same commit:

- M10.3 (geolocation/timezone/locale overrides) — content scripts at
  `document_start`, no new permission expected beyond host patterns.
- M10.4 (hostname reporting + interstitial) — `webNavigation` or tabs
  access for navigations; hostname only, never full URLs.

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

## Limits

- No live-browser test yet: script logic is covered by
  `tests/test_extension_webrtc.js` (stubbed APIs under Node). First real
  load test happens with a browser installed (noted as a gap in M10.2's
  report).
- The setting is per browser profile and resettable outside the extension.
