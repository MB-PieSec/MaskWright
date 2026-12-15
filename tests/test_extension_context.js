/* Browser context (M10.3): three parts under Node vm with stubbed APIs --
 * background.js.in's native-host relay, content.js's config picking and
 * injection, and overrides.js applied in a fake page world (geolocation,
 * timezone shift, Intl defaults, navigator language). */
"use strict";

const fs = require("fs");
const path = require("path");
const vm = require("vm");

let failures = 0;
function check(cond, label) {
  if (!cond) {
    failures++;
    console.error(`FAIL: ${label}`);
  }
}
const tick = () => new Promise((resolve) => setTimeout(resolve, 30));
const extFile = (name) =>
  fs.readFileSync(path.join(__dirname, "..", "extension", name), "utf8");

/* ---- background relay ------------------------------------------------- */
async function testBackgroundRelay() {
  const posted = [];
  let portReply = null;
  let disconnects = 0;
  const fakePort = {
    postMessage: (msg) => posted.push(msg),
    disconnect: () => { disconnects++; },
    onMessage: { addListener: (fn) => { fakePort._onMsg = fn; } },
    onDisconnect: { addListener: () => {} },
  };
  let messageListener = null;
  const sandbox = {
    console: { warn: () => {}, log: () => {}, error: () => {} },
    chrome: {
      privacy: { network: { webRTCIPHandlingPolicy: {
        get: async () => ({ value: "disable_non_proxied_udp",
                            levelOfControl: "controlled_by_this_extension" }),
        set: async () => {},
      } } },
      runtime: {
        onInstalled: { addListener: () => {} },
        onStartup: { addListener: () => {} },
        onMessage: { addListener: (fn) => { messageListener = fn; } },
        connectNative: (name) => {
          fakePort._name = name;
          return fakePort;
        },
      },
    },
  };
  sandbox.globalThis = sandbox;
  vm.createContext(sandbox);
  vm.runInContext(extFile("background.js.in"), sandbox);
  await tick();
  check(typeof messageListener === "function", "background: onMessage registered");

  const responses = [];
  const ret = messageListener(
    { mz: "context", host: "bank.example" }, {},
    (reply) => responses.push(reply));
  check(posted.length === 1 && posted[0].cmd === "browser-context" &&
        posted[0].host === "bank.example" && posted[0].id === 1,
        `background: forwarded message wrong: ${JSON.stringify(posted)}`);
  check(fakePort._name.endsWith("_native_host"),
        `background: native host name: ${fakePort._name}`);

  portReply = { id: 1, ok: 1, tz: "Europe/Berlin" };
  fakePort._onMsg(portReply);
  await ret;
  await tick();
  check(responses.length === 1 && responses[0] === portReply,
        "background: daemon reply not passed through");
  check(disconnects === 1, "background: port not disconnected after reply");

  // Unrelated messages are ignored (no host connection).
  const before = posted.length;
  messageListener({ hello: 1 }, {}, () => {});
  check(posted.length === before, "background: unrelated message forwarded");

  // Chromium needs the nativeMessaging permission for connectNative;
  // without it Brave/Chrome refuse the port and lookups must degrade to
  // {ok: 0} with a warning, never a hang or a throw into the page.
  check(extFile("manifest.chromium.json.in").includes('"nativeMessaging"'),
        "manifest: chromium lacks nativeMessaging permission");

  const warnings = [];
  let failListener = null;
  const sandbox2 = {
    console: { warn: (...a) => warnings.push(a.join(" ")), log: () => {},
               error: () => {} },
    chrome: {
      privacy: { network: { webRTCIPHandlingPolicy: {
        get: async () => ({ value: "disable_non_proxied_udp",
                            levelOfControl: "controlled_by_this_extension" }),
        set: async () => {},
      } } },
      runtime: {
        onInstalled: { addListener: () => {} },
        onStartup: { addListener: () => {} },
        onMessage: { addListener: (fn) => { failListener = fn; } },
        connectNative: () => { throw new Error("nativeMessaging permission missing"); },
      },
    },
  };
  sandbox2.globalThis = sandbox2;
  vm.createContext(sandbox2);
  vm.runInContext(extFile("background.js.in"), sandbox2);
  await tick();
  const fallback = await failListener({ mz: "context", host: "x.example" }, {},
                                      () => {});
  check(fallback && fallback.ok === 0,
        `background: dead host should resolve ok:0, got ${JSON.stringify(fallback)}`);
  check(warnings.some((w) => w.includes("connectNative failed")),
        `background: no warning on connectNative failure: ${JSON.stringify(warnings)}`);
}

/* ---- content script --------------------------------------------------- */
async function testContentScript() {
  const injected = [];
  const contentWarnings = [];
  const sandbox = {
    console: { warn: (...a) => contentWarnings.push(a.join(" ")),
               log: () => {}, error: () => {} },
    setTimeout,
    location: { hostname: "bank.example" },
    document: {
      createElement: () => {
        const el = {
          textContent: "",
          remove: () => {},
        };
        return el;
      },
      documentElement: {
        appendChild: (el) => injected.push(el.textContent),
      },
      head: { appendChild: () => {} },
    },
    fetch: async (url) => {
      check(String(url).includes("overrides.js"), `content: fetched ${url}`);
      return { text: async () => extFile("overrides.js") };
    },
    chrome: {
      runtime: {
        getURL: (p) => "chrome-extension://x/" + p,
        sendMessage: (msg, cb) => {
          check(msg.host === "bank.example",
                `content: asked wrong thing: ${JSON.stringify(msg)}`);
          if (msg.mz === "visit") {
            cb({ id: 2, ok: 1, blocked: 0, checked: 1 });
          } else {
            cb({ id: 1, ok: 1, tz: "Europe/Berlin", locale: "de_DE.UTF-8",
                 lat: "52.5200", lon: "13.4050", country: "DE" });
          }
        },
      },
    },
  };
  sandbox.globalThis = sandbox;
  // Make sendMessage callback-style (no promise) to exercise that branch.
  vm.createContext(sandbox);
  vm.runInContext(extFile("content.js"), sandbox);
  await tick();
  check(injected.length === 1, `content: ${injected.length} scripts injected`);
  if (injected.length === 1) {
    const text = injected[0];
    check(text.includes('"tz":"Europe/Berlin"'), "content: tz not embedded");
    check(text.includes('"lat":52.52'), "content: lat not parsed to number");
    check(text.includes("__mzApply"), "content: apply call missing");
  }
  check(contentWarnings.some((w) => w.includes("injection blocked")),
        `content: CSP-detection warning missing: ${JSON.stringify(contentWarnings)}`);
}

async function testContentMainBridge() {
  const events = [];
  const injected = [];
  const sandbox = {
    console: { warn: () => {}, log: () => {}, error: () => {} },
    setTimeout,
    location: { hostname: "bank.example" },
    document: {
      createElement: () => ({ textContent: "", remove: () => {} }),
      documentElement: {
        appendChild: (el) => injected.push(el.textContent),
        getAttribute: (name) => (name === "data-mz-main" ? "1" : null),
      },
      head: { appendChild: () => {} },
    },
    fetch: async () => { throw new Error("fetch must not run on MAIN path"); },
    chrome: {
      runtime: {
        getURL: (fp) => "chrome-extension://x/" + fp,
        sendMessage: (msg, cb) => cb(
          msg.mz === "visit"
            ? { id: 2, ok: 1, blocked: 0, checked: 1 }
            : { id: 1, ok: 1, tz: "Europe/Berlin", locale: "",
                lat: "", lon: "" }),
      },
    },
    CustomEvent: class {
      constructor(type, init) { this.type = type; this.detail = init.detail; }
    },
  };
  sandbox.window = sandbox;
  sandbox.__mzMainReady = true;
  sandbox.dispatchEvent = (e) => { events.push(e); return true; };
  sandbox.globalThis = sandbox;
  vm.createContext(sandbox);
  vm.runInContext(extFile("content.js"), sandbox);
  await tick();
  check(events.length === 1 && events[0].type === "mz:cfg" &&
        events[0].detail.tz === "Europe/Berlin",
        `content MAIN: wrong bridge event ${JSON.stringify(events)}`);
  check(injected.length === 0, "content MAIN: script element injected anyway");
}

/* ---- page-world overrides ---------------------------------------------- */
function testOverrides() {
  const sandbox = {
    console,
    navigator: {},
  };
  sandbox.window = sandbox;
  vm.createContext(sandbox);
  vm.runInContext(extFile("overrides.js"), sandbox);
  check(typeof sandbox.__mzApply === "function", "overrides: __mzApply missing");

  // Expected hour from the real clock outside the sandbox (the sandbox
  // Date is the fake one by the time we compare).
  const berlinHourNow = () => Number(new Intl.DateTimeFormat("en-US", {
    timeZone: "Europe/Berlin", hour: "numeric", hourCycle: "h23",
  }).formatToParts(new Date()).find((p) => p.type === "hour").value);

  sandbox.__mzApply({ tz: "Europe/Berlin", locale: "de_DE.UTF-8",
                      lat: 52.52, lon: 13.405 });

  check(sandbox.navigator.language === "de-DE",
        `overrides: navigator.language=${sandbox.navigator.language}`);
  check(JSON.stringify(sandbox.navigator.languages) ===
        JSON.stringify(["de-DE", "de"]),
        `overrides: languages=${JSON.stringify(sandbox.navigator.languages)}`);
  check(typeof sandbox.navigator.geolocation.getCurrentPosition === "function",
        "overrides: geolocation not installed");

  let pos = null;
  sandbox.navigator.geolocation.getCurrentPosition((p) => { pos = p; });
  check(pos && pos.coords.latitude === 52.52 && pos.coords.longitude === 13.405 &&
        pos.coords.accuracy === 5000,
        `overrides: bad position ${JSON.stringify(pos)}`);

  const hourViaFakeDate = new sandbox.Date().getHours();
  check(hourViaFakeDate === berlinHourNow(),
        `overrides: FakeDate hour ${hourViaFakeDate} != Berlin ${berlinHourNow()}`);

  // Explicit instants are presented in the target zone too, and the
  // stored instant stays real (revision 6: no system-zone label leak).
  // 2026-01-15 12:00 UTC is 13:00 CET in Berlin (offset -60 minutes).
  {
    const instant = Date.UTC(2026, 0, 15, 12, 0, 0);
    const explicit = new sandbox.Date(instant);
    check(explicit.getHours() === 13,
          `overrides: explicit instant hour ${explicit.getHours()} != 13`);
    check(explicit.getFullYear() === 2026 && explicit.getMonth() === 0 &&
          explicit.getDate() === 15 && explicit.getDay() === 4,
          `overrides: explicit date fields wrong: ${explicit.toString()}`);
    check(explicit.getTimezoneOffset() === -60,
          `overrides: getTimezoneOffset ${explicit.getTimezoneOffset()} != -60`);
    check(explicit.getUTCHours() === 12,
          `overrides: UTC hour moved: ${explicit.getUTCHours()}`);
    check(explicit.toISOString() === new Date(instant).toISOString(),
          `overrides: toISOString moved the instant: ${explicit.toISOString()}`);
    check(!explicit.toString().includes("Iran") &&
          explicit.toString().includes("GMT+0100") &&
          explicit.toString().includes("13:00:00"),
          `overrides: toString leaks system zone: ${explicit.toString()}`);
    check(explicit.toLocaleDateString("en-US", { timeZone: "UTC" }) ===
          "1/15/2026",
          `overrides: explicit UTC option overridden: ${explicit.toLocaleDateString("en-US", { timeZone: "UTC" })}`);
    check(new sandbox.Date(NaN).toString() === "Invalid Date",
          "overrides: Invalid Date handling broken");
  }

  const tzDefault = vm.runInContext(
    "new Intl.DateTimeFormat().resolvedOptions().timeZone", sandbox);
  check(tzDefault === "Europe/Berlin",
        `overrides: Intl default tz=${tzDefault}`);
  const localeDefault = vm.runInContext(
    "new Intl.NumberFormat().resolvedOptions().locale", sandbox);
  check(localeDefault.startsWith("de"),
        `overrides: Intl default locale=${localeDefault}`);

  // The generated MAIN-world file (overrides core + bridge) must listen
  // for the mz:cfg event and apply the config it carries.
  const mainPath = path.join(__dirname, "..", "extension", "chromium",
                             "overrides-main.js");
  if (!fs.existsSync(mainPath)) {
    check(false, "overrides-main.js missing (run cmake configure first)");
  } else {
    const listeners = {};
    const markerAttrs = {};
    const sandbox3 = {
      console, navigator: {},
      document: {
        documentElement: {
          setAttribute: (k, v) => { markerAttrs[k] = v; },
        },
      },
    };
    sandbox3.window = sandbox3;
    sandbox3.addEventListener = (type, fn) => { listeners[type] = fn; };
    vm.createContext(sandbox3);
    vm.runInContext(fs.readFileSync(mainPath, "utf8"), sandbox3);
    check(sandbox3.__mzMainReady === true, "bridge: __mzMainReady not set");
    check(markerAttrs["data-mz-main"] === "1",
          "bridge: DOM marker attribute not set (isolated world cannot see globals)");
    check(typeof listeners["mz:cfg"] === "function", "bridge: no mz:cfg listener");
    listeners["mz:cfg"]({ detail: { tz: "Europe/Berlin",
                                     locale: "de_DE.UTF-8",
                                     lat: 52.52, lon: 13.405 } });
    check(sandbox3.navigator.language === "de-DE",
          "bridge: config from event not applied");
    check(extFile("manifest.chromium.json.in").includes('"world": "MAIN"'),
          "manifest: chromium lacks MAIN world content script");
  }

  // An unknown tz must be refused, not spoofed.
  const sandbox2 = { console, navigator: {} };
  sandbox2.window = sandbox2;
  vm.createContext(sandbox2);
  vm.runInContext(extFile("overrides.js"), sandbox2);
  const RealDate2 = vm.runInContext("Date", sandbox2);
  sandbox2.__mzApply({ tz: "Mars/Olympus", locale: "", lat: null, lon: null });
  check(vm.runInContext("Date", sandbox2) === RealDate2,
        "overrides: bogus tz replaced Date anyway");
}

(async () => {
  await testBackgroundRelay();
  await testContentScript();
  await testContentMainBridge();
  testOverrides();
  if (failures > 0) {
    console.error(`extension context: ${failures} check(s) failed`);
    process.exit(1);
  }
  console.log("extension context: all checks passed");
})().catch((err) => {
  console.error(err);
  process.exit(1);
});
