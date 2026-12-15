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

      class FakeDate extends RealDate {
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
          return this._localeFormat(locales, options, {});
        }
        toLocaleDateString(locales, options) {
          return this._localeFormat(locales, options, { timeZone: tz });
        }
        toLocaleTimeString(locales, options) {
          return this._localeFormat(locales, options, { timeZone: tz });
        }
        _localeFormat(locales, options, extra) {
          const ms = this.getTime();
          if (!Number.isFinite(ms)) return "Invalid Date";
          const opts = Object.assign({}, options, extra);
          if (!opts.timeZone) opts.timeZone = tz;
          return new RealIntl.DateTimeFormat(locales, opts)
            .format(new RealDate(ms));
        }
      }
      try { W.Date = FakeDate; } catch (err) { /* frozen */ }
    }
  }

  // Locale: navigator language(s) + Intl constructor defaults.
  const lang = toBcp47(cfg.locale);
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
};
