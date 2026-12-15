/* Maskwright extension background script (Tier 3).
 *
 * WebRTC policy (M10.2, F3): force the browser privacy setting
 * webRTCIPHandlingPolicy to "disable_non_proxied_udp" -- the most
 * restrictive mode that does not break WebRTC outright. Less private modes
 * expose local/private ICE candidates (real LAN addresses behind NAT);
 * "proxy_only" would go further but breaks peer connections that have no
 * TURN-over-TCP path, so it is not the default here.
 *
 * Verified against MDN (privacy.network) and Chromium's privacy API docs:
 * both expose the same values through a setting object with get()/set()
 * and levelOfControl. Firefox uses the promise-based browser.* namespace,
 * Chromium MV3 the chrome.* namespace (also promise-returning); both are
 * handled by preferring `browser` when present.
 *
 * Applied at load and re-applied on install/startup, because the setting
 * belongs to the browser profile and can be reset outside our control.
 * If another extension or enterprise policy controls it, we log that and
 * leave it alone -- the leak self-test (M11.1) is what surfaces it.
 */
"use strict";

const WEBRTC_POLICY = "disable_non_proxied_udp";
const api = globalThis.browser || globalThis.chrome;

async function applyWebrtcPolicy() {
  const setting = api && api.privacy && api.privacy.network &&
    api.privacy.network.webRTCIPHandlingPolicy;
  if (!setting) {
    console.warn("maskwright: webRTCIPHandlingPolicy unavailable in this browser");
    return false;
  }

  const current = await setting.get({});
  if (current.levelOfControl !== "controllable_by_this_extension" &&
      current.levelOfControl !== "controlled_by_this_extension") {
    console.warn(
      "maskwright: webRTCIPHandlingPolicy is not controllable here " +
      `(levelOfControl=${current.levelOfControl}, value=${current.value}); ` +
      "WebRTC addresses may leak until the controlling policy is removed");
    return false;
  }

  if (current.value !== WEBRTC_POLICY) {
    await setting.set({ value: WEBRTC_POLICY });
  }

  const applied = await setting.get({});
  if (applied.value !== WEBRTC_POLICY) {
    console.warn(
      `maskwright: WebRTC policy did not stick (value=${applied.value})`);
    return false;
  }
  return true;
}

if (api && api.runtime) {
  if (api.runtime.onInstalled) {
    api.runtime.onInstalled.addListener(() => { applyWebrtcPolicy(); });
  }
  if (api.runtime.onStartup) {
    api.runtime.onStartup.addListener(() => { applyWebrtcPolicy(); });
  }
}

applyWebrtcPolicy();
