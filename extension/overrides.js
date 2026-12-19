/* Page-world overrides (M10.3). Injected by content.js as a <script> in
 * the page's main world, then called as window.__mzApply(cfg) where cfg is
 * {tz, locale, lat, lon} from the daemon's browser-context reply (empty
 * fields mean "no override"). Everything is best-effort: a page that
 * freezes its globals (hardened sites) simply keeps the real values.
 *
 * Honest limits, by design:
 * - Timezone: a virtual Date whose local getters, getTimezoneOffset and
 *   toString family are computed in the target zone from the real
 *   instant (toISOString/UTC stay truthful), and Intl defaults to the
 *   target zone. set*() methods keep system-zone semantics, and the
 *   subclass itself is fingerprint-detectable (see README).
 * - Locale: navigator.language(s) and Intl defaults only. The
 *   Accept-Language header is not changed here (declarativeNetRequest
 *   rules are a separate design, see extension/README.md).
 * - Geolocation: getCurrentPosition/watchPosition return the city-level
 *   fix; the Permissions API reports "granted" for geolocation.
 */
window.__mzApply = function (cfg) {
  "use strict";
  const W = window;
  const RealDate = Date;
  const RealIntl = Intl;

  function toBcp47(locale) {
    if (typeof locale !== "string" || !locale) return null;
    const clean = locale.split("@")[0].split(".")[0].replace(/_/g, "-");
    return /^[A-Za-z]{2,3}(-[A-Za-z0-9]+)*$/.test(clean) ? clean : null;
  }

  function defineGlobal(obj, prop, value) {
    try {
      Object.defineProperty(obj, prop, {
        value, configurable: true, writable: true,
      });
      return true;
    } catch (err) {
      return false;
    }
  }

  /* Wrap an Intl constructor so a missing locale/timeZone argument
   * defaults to ours. The original's prototype and statics are preserved,
   * and calling with explicit values passes through untouched. */
  function wrapIntl(name, locale, timeZone) {
    const Orig = RealIntl[name];
    if (typeof Orig !== "function") return;
    function Wrapped(locales, options) {
      const args = [locales, options];
      if (locale && args[0] === undefined) args[0] = locale;
      if (timeZone) {
        if (args[1] === undefined || args[1] === null) args[1] = {};
        const opts = Object.assign({}, args[1]);
        if (opts.timeZone === undefined) opts.timeZone = timeZone;
        args[1] = opts;
      }
      return new Orig(args[0], args[1]);
    }
    Wrapped.prototype = Orig.prototype;
    if (Orig.supportedLocalesOf) {
      Wrapped.supportedLocalesOf = Orig.supportedLocalesOf;
    }
    try { RealIntl[name] = Wrapped; } catch (err) { /* frozen Intl */ }
  }

  const lang = toBcp47(cfg.locale);

  /* Target-zone parts for an instant, from a cached en-US formatter
   * (numeric fields + weekday are locale-independent). This is the one
   * place zone math happens; offset minutes derive from the same parts
   * so getters, getTimezoneOffset and toString can never disagree. */
  const tzFormatters = new Map();
  function tzParts(tz, atMs, withZoneName) {
    const key = tz + (withZoneName ? "|zone" : "");
    let fmt = tzFormatters.get(key);
    if (!fmt) {
      const opts = {
        timeZone: tz, hourCycle: "h23", weekday: "short",
        year: "numeric", month: "2-digit", day: "2-digit",
        hour: "2-digit", minute: "2-digit", second: "2-digit",
      };
      if (withZoneName) opts.timeZoneName = "long";
      fmt = new RealIntl.DateTimeFormat("en-US", opts);
      tzFormatters.set(key, fmt);
    }
    const parts = {};
    for (const p of fmt.formatToParts(new RealDate(atMs))) {
      parts[p.type] = p.value;
    }
    return parts;
  }

  function tzOffsetMinutes(tz, atMs) {
    const parts = tzParts(tz, atMs, false);
    const asUTC = RealDate.UTC(
      Number(parts.year), Number(parts.month) - 1, Number(parts.day),
      Number(parts.hour) % 24, Number(parts.minute), Number(parts.second));
    return Math.round((asUTC - Math.floor(atMs / 1000) * 1000) / 60000);
  }

  // Geolocation: city-level fix from the daemon (already jittered there).
  if (typeof cfg.lat === "number" && typeof cfg.lon === "number" &&
      Number.isFinite(cfg.lat) && Number.isFinite(cfg.lon)) {
    const position = {
      coords: {
        latitude: cfg.lat, longitude: cfg.lon, accuracy: 5000,
        altitude: null, altitudeAccuracy: null,
        heading: null, speed: null,
      },
      timestamp: RealDate.now(),
    };
    const fakeGeo = {
      getCurrentPosition: (ok) => { if (ok) ok(position); },
      watchPosition: (ok) => { if (ok) ok(position); return 1; },
      clearWatch: () => {},
    };
    if (!defineGlobal(W.navigator, "geolocation", fakeGeo) &&
        W.navigator.geolocation) {
      try { Object.assign(W.navigator.geolocation, fakeGeo); } catch (err) {}
    }
    const perms = W.navigator.permissions;
    if (perms && typeof perms.query === "function") {
      const origQuery = perms.query.bind(perms);
      perms.query = (desc) => {
        if (desc && desc.name === "geolocation") {
          return Promise.resolve({
            name: "geolocation", state: "granted", onchange: null,
          });
        }
        return origQuery(desc);
      };
    }
  }

  // Timezone: a virtual Date in the target zone (M10.3 revision 6). The
  // stored instant stays real (toISOString/UTC getters stay truthful);
  // the local getters, getTimezoneOffset and the toString family are
  // computed in the target zone, so no "GMT+0330 (Iran Standard Time)"
  // style label leaks the system zone. Known residual: set*() methods
  // keep system-zone semantics, and a subclassed Date is detectable by
  // fingerprinting that looks for it (F17: documented, not promised).
  const tz = typeof cfg.tz === "string" && cfg.tz ? cfg.tz : null;
  if (tz) {
    let usable = true;
    try {
      new RealIntl.DateTimeFormat("en-US", { timeZone: tz });
    } catch (err) {
      usable = false; // unknown zone id: spoofing one would be worse
    }
    if (usable) {
      const DOW = { Sun: 0, Mon: 1, Tue: 2, Wed: 3, Thu: 4, Fri: 5, Sat: 6 };
      const MONTHS = ["Jan", "Feb", "Mar", "Apr", "May", "Jun",
                      "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"];
      const pad2 = (n) => String(n).padStart(2, "0");

      function zoneString(ms) {
        const parts = tzParts(tz, ms, true);
        const offMin = tzOffsetMinutes(tz, ms);
        const sign = offMin >= 0 ? "+" : "-";
        const abs = Math.abs(offMin);
        const gmt = "GMT" + sign + pad2(Math.floor(abs / 60)) + pad2(abs % 60);
        const datePart =
          parts.weekday + " " + MONTHS[Number(parts.month) - 1] + " " +
          pad2(Number(parts.day)) + " " + parts.year;
        const timePart =
          pad2(Number(parts.hour) % 24) + ":" + pad2(Number(parts.minute)) +
          ":" + pad2(Number(parts.second));
        return {
          datePart, timePart, gmt,
          zoneName: parts.timeZoneName || "",
          offMin, parts,
        };
      }

      class FakeDateImpl extends RealDate {
        constructor(...args) {
          if (args.length === 0) {
            super(RealDate.now());
          } else {
            super(...args);
          }
        }
        static now() {
          return RealDate.now();
        }
        _parts() {
          const ms = this.getTime();
          return Number.isFinite(ms) ? tzParts(tz, ms, false) : null;
        }
        getFullYear() {
          const p = this._parts();
          return p ? Number(p.year) : NaN;
        }
        getMonth() {
          const p = this._parts();
          return p ? Number(p.month) - 1 : NaN;
        }
        getDate() {
          const p = this._parts();
          return p ? Number(p.day) : NaN;
        }
        getDay() {
          const p = this._parts();
          return p ? DOW[p.weekday] : NaN;
        }
        getHours() {
          const p = this._parts();
          return p ? Number(p.hour) % 24 : NaN;
        }
        getMinutes() {
          const p = this._parts();
          return p ? Number(p.minute) : NaN;
        }
        getSeconds() {
          const p = this._parts();
          return p ? Number(p.second) : NaN;
        }
        getYear() {
          const y = this.getFullYear();
          return Number.isFinite(y) ? y - 1900 : NaN;
        }
        getTimezoneOffset() {
          const ms = this.getTime();
          return Number.isFinite(ms) ? -tzOffsetMinutes(tz, ms) : NaN;
        }
        toString() {
          const ms = this.getTime();
          if (!Number.isFinite(ms)) return "Invalid Date";
          const z = zoneString(ms);
          return z.datePart + " " + z.timePart + " " + z.gmt +
            " (" + z.zoneName + ")";
        }
        toDateString() {
          const ms = this.getTime();
          if (!Number.isFinite(ms)) return "Invalid Date";
          return zoneString(ms).datePart;
        }
        toTimeString() {
          const ms = this.getTime();
          if (!Number.isFinite(ms)) return "Invalid Date";
          const z = zoneString(ms);
          return z.timePart + " " + z.gmt + " (" + z.zoneName + ")";
        }
        toLocaleString(locales, options) {
          return this._localeFormat("toLocaleString", locales, options);
        }
        toLocaleDateString(locales, options) {
          return this._localeFormat("toLocaleDateString", locales, options);
        }
        toLocaleTimeString(locales, options) {
          return this._localeFormat("toLocaleTimeString", locales, options);
        }
        _localeFormat(method, locales, options) {
          const ms = this.getTime();
          if (!Number.isFinite(ms)) return "Invalid Date";
          const opts = options === undefined || options === null
            ? {}
            : Object.assign({}, Object(options));
          if (opts.timeZone === undefined) opts.timeZone = tz;
          const loc = locales === undefined && lang ? lang : locales;
          return RealDate.prototype[method].call(new RealDate(ms), loc,
                                                   opts);
        }
      }
      function FakeDate(...args) {
        if (!new.target) {
          const z = zoneString(RealDate.now());
          return z.datePart + " " + z.timePart + " " + z.gmt +
            " (" + z.zoneName + ")";
        }
        return Reflect.construct(FakeDateImpl, args, new.target);
      }
      FakeDate.prototype = FakeDateImpl.prototype;
      FakeDate.prototype.constructor = FakeDate;
      Object.setPrototypeOf(FakeDate, RealDate);
      FakeDate.now = function () { return RealDate.now(); };
      try { W.Date = FakeDate; } catch (err) { /* frozen */ }
    }
  }

  // Locale: navigator language(s) + Intl constructor defaults.
  if (lang) {
    defineGlobal(W.navigator, "language", lang);
    const base = lang.split("-")[0];
    defineGlobal(W.navigator, "languages",
                 base === lang ? [lang] : [lang, base]);
  }

  if (lang) {
    wrapIntl("DateTimeFormat", lang, tz);
    wrapIntl("NumberFormat", lang, null);
    wrapIntl("Collator", lang, null);
  } else if (tz) {
    wrapIntl("DateTimeFormat", null, tz);
  }

  // Fingerprint consistency (M10.6, F17): everything below is derived
  // deterministically from the daemon's per-profile seed -- the same
  // profile presents the same values on every visit and session (stable
  // beats random). These are script-level overrides: detectable by
  // fingerprinting that looks for them. HTTP-layer headers are separate:
  // Accept-Language is set by a declarativeNetRequest rule in the
  // background; the UA pinning here is JS-visible only.
  const seed = (typeof cfg.seed === "number" && Number.isFinite(cfg.seed))
    ? (cfg.seed >>> 0) : null;

  if (seed !== null) {
    // Stateless deterministic noise in [-1, 1] for a coordinate/index.
    function fpNoise(a, b, c) {
      let h = seed | 0;
      h = Math.imul(h ^ Math.imul(a | 0, 374761393), 668265263);
      h = Math.imul(h ^ Math.imul(b | 0, 2246822519), 3266489917);
      h = Math.imul(h ^ Math.imul(c | 0, 668265263), 374761393);
      h ^= h >>> 13;
      h = Math.imul(h, 1274126177);
      h ^= h >>> 16;
      return ((h >>> 0) % 3) - 1;
    }

    // Canvas: perturb readbacks (±1 per channel, alpha untouched).
    // getImageData returns a caller-owned copy, so perturbing its pixels
    // is safe. toDataURL/toBlob export a perturbed copy (built with the
    // saved originals, so no double perturbation and no recursion);
    // tainted canvases throw in the copy path and fall back to the
    // original behaviour.
    if (typeof HTMLCanvasElement !== "undefined" &&
        HTMLCanvasElement.prototype &&
        typeof CanvasRenderingContext2D !== "undefined" &&
        CanvasRenderingContext2D.prototype) {
      const perturbPixels = (data, w, x0, y0) => {
        const pixels = Math.floor(data.length / 4);
        for (let p = 0; p < pixels; p++) {
          const i = p * 4;
          const px = x0 + (p % w);
          const py = y0 + Math.floor(p / w);
          data[i] += fpNoise(px, py, i);
          data[i + 1] += fpNoise(px, py, i + 1);
          data[i + 2] += fpNoise(px, py, i + 2);
        }
      };
      const origGetImageData =
        CanvasRenderingContext2D.prototype.getImageData;
      if (typeof origGetImageData === "function") {
        CanvasRenderingContext2D.prototype.getImageData =
          function (x, y, w, h) {
            const img = origGetImageData.call(this, x, y, w, h);
            try {
              perturbPixels(img.data, img.width, x, y);
            } catch (err) { /* return the unperturbed copy */ }
            return img;
          };
      }
      const perturbedCopy = (canvas) => {
        const copy = document.createElement("canvas");
        copy.width = canvas.width;
        copy.height = canvas.height;
        const cctx = copy.getContext("2d");
        cctx.drawImage(canvas, 0, 0);
        const img = origGetImageData.call(cctx, 0, 0,
                                          copy.width, copy.height);
        perturbPixels(img.data, img.width, 0, 0);
        cctx.putImageData(img, 0, 0);
        return copy;
      };
      const tune = (canvas) => {
        try { return perturbedCopy(canvas); } catch (err) { return canvas; }
      };
      const origToDataURL = HTMLCanvasElement.prototype.toDataURL;
      if (typeof origToDataURL === "function") {
        HTMLCanvasElement.prototype.toDataURL = function (type, quality) {
          return origToDataURL.call(tune(this), type, quality);
        };
      }
      const origToBlob = HTMLCanvasElement.prototype.toBlob;
      if (typeof origToBlob === "function") {
        HTMLCanvasElement.prototype.toBlob = function (cb, type, quality) {
          return origToBlob.call(tune(this), cb, type, quality);
        };
      }
    }

    // Audio: one tiny deterministic perturbation per buffer (WeakSet, so
    // repeated reads never accumulate), plus per copyFromChannel call.
    if (typeof AudioBuffer !== "undefined" && AudioBuffer.prototype) {
      const tuned = new WeakSet();
      const perturbSamples = (data, channel) => {
        for (let i = 0; i < data.length; i++) {
          data[i] += fpNoise(i, channel, 12207031) * 0.0001;
        }
      };
      const origGetChannelData = AudioBuffer.prototype.getChannelData;
      if (typeof origGetChannelData === "function") {
        AudioBuffer.prototype.getChannelData = function (channel) {
          const data = origGetChannelData.call(this, channel);
          if (!tuned.has(this)) {
            tuned.add(this);
            perturbSamples(data, channel || 0);
          }
          return data;
        };
      }
      const origCopyFromChannel = AudioBuffer.prototype.copyFromChannel;
      if (typeof origCopyFromChannel === "function") {
        AudioBuffer.prototype.copyFromChannel =
          function (target, channel, offset) {
            const r = origCopyFromChannel.call(this, target, channel,
                                               offset);
            perturbSamples(target, channel || 0);
            return r;
          };
      }
    }

    // Screen coherence: a plausible fixed display picked by the seed.
    // window.innerWidth/innerHeight are left alone (the real window).
    {
      const RES = [[1920, 1080], [1536, 864], [2560, 1440],
                   [1366, 768], [1440, 900], [1680, 1050]];
      const DPR = [1, 1, 1, 1.25, 1.5];
      const res = RES[seed % RES.length];
      const dpr = DPR[Math.floor(seed / 7) % DPR.length];
      if (W.screen) {
        defineGlobal(W.screen, "width", res[0]);
        defineGlobal(W.screen, "height", res[1]);
        defineGlobal(W.screen, "availWidth", res[0]);
        defineGlobal(W.screen, "availHeight", res[1]);
        defineGlobal(W.screen, "colorDepth", 24);
        defineGlobal(W.screen, "pixelDepth", 24);
      }
      defineGlobal(W, "devicePixelRatio", dpr);
    }

    // User-agent: pin the version of the *same* family/platform the
    // browser already presents (never a cross-browser costume, which
    // would incohere with every other signal). JS-visible only; the
    // HTTP header keeps the real version -- documented limit.
    {
      const ua = W.navigator.userAgent || "";
      let pinned = null;
      let major = 0;
      let ff = /Firefox\/(\d+)/.exec(ua);
      let ch = /Chrome\/(\d+)/.exec(ua);
      if (ff && !ch) {
        major = 115 + (seed % 28);
        pinned = ua.replace(/Firefox\/[\d.]+/, "Firefox/" + major + ".0")
                   .replace(/rv:[\d.]+/, "rv:" + major + ".0");
      } else if (ch) {
        major = 120 + (seed % 15);
        pinned = ua.replace(/Chrome\/[\d.]+/, "Chrome/" + major + ".0.0.0");
      }
      if (pinned && pinned !== ua) {
        defineGlobal(W.navigator, "userAgent", pinned);
        const uad = W.navigator.userAgentData;
        if (uad && typeof uad.getHighEntropyValues === "function") {
          const origGEHV = uad.getHighEntropyValues.bind(uad);
          uad.getHighEntropyValues = (hints) =>
            origGEHV(hints).then((data) => {
              if (Array.isArray(data.brands)) {
                data.brands = data.brands.map((b) => {
                  if (/Chrome|Chromium|Google Chrome|Microsoft Edge|Brave/
                      .test(b.brand)) {
                    return { brand: b.brand, version: String(major) };
                  }
                  return b;
                });
              }
              if (typeof data.uaFullVersion === "string") {
                data.uaFullVersion = major + ".0.0.0";
              }
              return data;
            });
        }
      }
    }
  }
};
