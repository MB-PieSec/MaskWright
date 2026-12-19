/* Interstitial page logic (M10.4). Shows the descriptive mismatch
 * warning and offers the four daemon actions. All values come from the
 * daemon via URL parameters set by the background script, and are only
 * ever inserted as textContent. The original page URL is transient (tab
 * URL only); the daemon itself only ever receives the hostname. */
"use strict";

const api = globalThis.browser || globalThis.chrome;
const params = new URLSearchParams(location.search);

function param(name) {
  const v = params.get(name);
  return v === null ? "" : v;
}

const site = param("site");
const targetUrl = param("url");

function describe(ip, where) {
  const whereText = where ? " (" + where + ")" : "";
  return ip ? ip + whereText : "an unknown address" + whereText;
}

document.getElementById("mz-site").textContent = site || "This site";
document.getElementById("mz-seen").textContent =
  describe(param("seen_ip"), param("seen_where"));
document.getElementById("mz-now").textContent =
  describe(param("now_ip"), param("now_where"));

function sendAction(mode) {
  const status = document.getElementById("mz-status");
  const msg = { mz: "site-action", site, mode };
  const done = (reply) => {
    if (reply && reply.ok === 1) {
      if (mode === 2) {
        location.href = "about:blank";
      } else if (targetUrl) {
        location.href = targetUrl;
      } else {
        status.textContent = "Allowed. Go back to return to the site.";
      }
    } else {
      status.textContent =
        "The daemon refused that action (it may have expired). " +
        "Go back and try loading the site again.";
    }
  };
  let finished = false;
  const doneOnce = (reply) => {
    if (finished) return;
    finished = true;
    done(reply);
  };
  let attempt;
  try {
    attempt = api.runtime.sendMessage(msg, doneOnce);
  } catch (err) {
    doneOnce(null);
    return;
  }
  if (attempt && typeof attempt.then === "function") {
    attempt.then(doneOnce, () => doneOnce(null));
  }
}

document.getElementById("mz-back")
  .addEventListener("click", () => { history.back(); });
document.getElementById("mz-allow")
  .addEventListener("click", () => { sendAction(0); });
document.getElementById("mz-remember")
  .addEventListener("click", () => { sendAction(1); });
document.getElementById("mz-block")
  .addEventListener("click", () => { sendAction(2); });
