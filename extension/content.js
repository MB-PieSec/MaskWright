/* Content script (isolated world, document_start, M10.3): asks the
 * background script for this host's browser context (daemon via native
 * host), then injects overrides.js into the page's main world with the
 * context embedded. Runs before page scripts where possible; the async
 * round-trip means a very fast page may still observe real values first
 * (documented limit in extension/README.md).
 *
 * Injection is a <script> element, which page Content-Security-Policy can
 * block on locked-down sites; those sites keep real values rather than
 * breaking. */
"use strict";

const api = globalThis.browser || globalThis.chrome;

let overridesText = null;

function askContextWith(msg) {
  // One send only: supply the callback on the call itself, and also chain a
  // returned thenable (modern promise-style APIs) behind a settled guard.
  return new Promise((resolve, reject) => {
    let settled = false;
    const settle = (ok, value) => {
      if (settled) return;
      settled = true;
      if (ok) resolve(value); else reject(value);
    };
    let attempt;
    try {
      attempt = api.runtime.sendMessage(msg, (reply) => settle(true, reply));
    } catch (err) {
      settle(false, err);
      return;
    }
    if (attempt && typeof attempt.then === "function") {
      attempt.then((reply) => settle(true, reply),
                   (err) => settle(false, err));
    }
  });
}

function askContext(host) {
  return askContextWith({ mz: "context", host });
}

/* Only fields the daemon actually provided become overrides. Coordinates
 * arrive as strings (flat IPC shape) and are parsed here; a non-numeric
 * pair is dropped rather than spoofed. */
function pickConfig(ctx) {
  const cfg = { tz: "", locale: "", lat: null, lon: null, seed: null };
  if (!ctx || ctx.ok !== 1) return cfg;
  if (typeof ctx.tz === "string") cfg.tz = ctx.tz;
  if (typeof ctx.locale === "string") cfg.locale = ctx.locale;
  if (typeof ctx.seed === "number" && Number.isFinite(ctx.seed)) {
    cfg.seed = ctx.seed >>> 0;
  }
  const lat = parseFloat(ctx.lat);
  const lon = parseFloat(ctx.lon);
  if (Number.isFinite(lat) && Number.isFinite(lon)) {
    cfg.lat = lat;
    cfg.lon = lon;
  }
  return cfg;
}

async function applyContext() {
  // Visit first (M10.4): if the daemon's site memory says this site was
  // last seen on a different IP, the background redirects this tab to the
  // interstitial page and there is nothing to override on this load.
  try {
    const visit = await askContextWith({ mz: "visit",
                                         host: location.hostname,
                                         url: location.href });
    if (visit && visit.ok === 1 && visit.blocked === 1) {
      return;
    }
  } catch (err) {
    console.warn("steadipie: site-visit report failed", err);
  }

  let ctx;
  try {
    ctx = await askContext(location.hostname);
  } catch (err) {
    console.warn("steadipie: browser-context lookup failed", err);
    return; // background/host problem: apply nothing
  }
  const cfg = pickConfig(ctx);
  // Mode gating (M10.7): off = nothing; hardened-only = the hardened
  // launch carries protection, extension overrides stay out of the way.
  // Older daemons without a mode field keep applying (undefined).
  if (ctx && (ctx.mode === 0 || ctx.mode === 2)) {
    return;
  }
  if (!cfg.tz && !cfg.locale && cfg.lat === null && cfg.seed === null) {
    console.warn("steadipie: no browser context for this host", ctx);
    return;
  }

  // Chromium/Brave: overrides-main.js is already running in the MAIN
  // world (declared in the manifest) and only needs the config handed
  // over. MAIN-world extension scripts bypass page CSP, unlike the
  // inline-<script> injection below (Firefox path, CSP permitting).
  // NOTE: JS globals are per-world, so a flag set in the MAIN world is
  // invisible here. The MAIN script signals through a DOM attribute
  // instead (the DOM is shared). __mzMainReady is checked too for
  // same-world/test setups.
  let mainReady = false;
  try {
    mainReady = !!window.__mzMainReady ||
      !!(document.documentElement &&
         document.documentElement.getAttribute("data-mz-main"));
  } catch (err) {
    mainReady = false;
  }
  if (mainReady) {
    window.dispatchEvent(new CustomEvent("mz:cfg", { detail: cfg }));
    return;
  }

  if (!overridesText) {
    const res = await fetch(api.runtime.getURL("overrides.js"));
    overridesText = await res.text();
  }
  const script = document.createElement("script");
  script.textContent =
    "window.__mzCfg = " + JSON.stringify(cfg) + ";\n" +
    overridesText +
    "\nwindow.__mzApply(window.__mzCfg);\n";
  (document.documentElement || document.head).appendChild(script);
  script.remove();
  // If the page CSP refused the inline script, __mzApply never runs and
  // the real values stay. Detect that instead of failing silently.
  setTimeout(() => {
    if (!document.defaultView || !document.defaultView.__mzCfg) {
      console.warn("steadipie: override injection blocked (page CSP?)");
    }
  }, 0);
}

if (api && api.runtime && location.hostname) {
  applyContext();
}
