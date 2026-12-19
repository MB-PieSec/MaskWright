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
const extJson = (name) => JSON.parse(extFile(name));

/* ---- background relay ------------------------------------------------- */
async function testBackgroundRelay() {
  const posted = [];
  const ports = [];
  const relayWarnings = [];
  let portReply = null;
  let disconnects = 0;
  const runtime = {
    onInstalled: { addListener: () => {} },
    onStartup: { addListener: () => {} },
    onMessage: { addListener: (fn) => { messageListener = fn; } },
    connectNative: (name) => openPort(name),
  };
  function openPort(name) {
    const p = {
      name, msgs: [], onMsg: null, disconnectFn: null, disconnected: false,
      postMessage: (msg) => {
        posted.push(msg);
        p.msgs.push(msg);
        if (msg.cmd === "browser-status") {
          setTimeout(() => {
            if (p.onMsg) p.onMsg({ id: 34, ok: 1, mode: 3 });
          }, 0);
        }
      },
      disconnect: () => { p.disconnected = true; disconnects++; },
      onMessage: { addListener: (fn) => { p.onMsg = fn; } },
      onDisconnect: { addListener: (fn) => { p.disconnectFn = fn; } },
      fireDisconnect: (err) => {
        runtime.lastError = err;
        if (p.disconnectFn) p.disconnectFn();
        delete runtime.lastError;
      },
    };
    ports.push(p);
    return p;
  }
  let messageListener = null;
  const sandbox = {
    setTimeout, clearTimeout,
    console: { warn: (...a) => relayWarnings.push(a.join(" ")),
               log: () => {}, error: () => {} },
    chrome: {
      privacy: { network: { webRTCIPHandlingPolicy: {
        get: async () => ({ value: "disable_non_proxied_udp",
                            levelOfControl: "controlled_by_this_extension" }),
        set: async () => {},
      } } },
      runtime,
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
  const ctxMsg = posted.find((m) => m.cmd === "browser-context");
  check(ctxMsg && ctxMsg.host === "bank.example" && ctxMsg.id === 32,
        `background: forwarded message wrong: ${JSON.stringify(posted)}`);
  const statusMsg = posted.find((m) => m.cmd === "browser-status");
  check(statusMsg && statusMsg.id === 34,
        `background: browser-status id wrong: ${JSON.stringify(posted)}`);
  check(ports.length > 0 && ports.every((p) => p.name.endsWith("_native_host")),
        `background: native host name: ${ports.map((p) => p.name)}`);

  const ctxPort = ports.find((p) =>
    p.msgs.some((m) => m.cmd === "browser-context"));
  check(ctxPort && ctxPort.onMsg, "background: context port missing");
  portReply = { id: 32, ok: 1, tz: "Europe/Berlin" };
  if (ctxPort && ctxPort.onMsg) ctxPort.onMsg(portReply);
  await ret;
  await tick();
  check(responses.length === 1 && responses[0] === portReply,
        "background: daemon reply not passed through");
  check(ctxPort && ctxPort.disconnected,
        "background: port not disconnected after reply");

  // Unrelated messages are ignored (no host connection).
  const before = posted.filter((m) => m.cmd === "browser-context").length;
  messageListener({ hello: 1 }, {}, () => {});
  check(posted.filter((m) => m.cmd === "browser-context").length === before,
        "background: unrelated message forwarded");

  // Chromium needs the nativeMessaging permission for connectNative;
  // without it Brave/Chrome refuse the port and lookups must degrade to
  // {ok: 0} with a warning, never a hang or a throw into the page.
  const chromiumManifest = extJson("manifest.chromium.json.in");
  const chromiumPermissions = Array.isArray(chromiumManifest.permissions)
    ? chromiumManifest.permissions : [];
  check(chromiumPermissions.includes("nativeMessaging"),
        "manifest: chromium lacks nativeMessaging permission");
  // Header-modifying dNR rules silently never apply under the plain
  // declarativeNetRequest permission; WithHostAccess is required.
  check(chromiumPermissions.includes("declarativeNetRequestWithHostAccess"),
        "manifest: chromium lacks declarativeNetRequestWithHostAccess");
  const ffManifest = extJson("manifest.firefox.json.in");
  const ffPermissions = Array.isArray(ffManifest.permissions)
    ? ffManifest.permissions : [];
  check(ffPermissions.includes("nativeMessaging"),
        "manifest: firefox lacks nativeMessaging permission");
  check(ffPermissions.includes("declarativeNetRequest"),
        "manifest: firefox lacks declarativeNetRequest permission");
  const ffHosts = Array.isArray(ffManifest.host_permissions)
    ? ffManifest.host_permissions : [];
  check(ffHosts.includes("<all_urls>"),
        "manifest: firefox lacks host_permissions <all_urls>");

  const warnings = [];
  let failListener = null;
  const sandbox2 = {
    setTimeout, clearTimeout,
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

  // Async native-host death mid-request: onDisconnect must resolve {ok:0}
  // and warn instead of waiting for the timeout or throwing into the page.
  const deadResponses = [];
  const deadRet = messageListener({ mz: "context", host: "dead.example" }, {},
                                  (r) => deadResponses.push(r));
  const deadPort = ports.find((p) =>
    p.msgs.some((m) => m.cmd === "browser-context" &&
                       m.host === "dead.example"));
  check(deadPort && deadPort.disconnectFn,
        "background: dead context port missing onDisconnect hook");
  if (deadPort) deadPort.fireDisconnect({ message: "native host has exited" });
  const deadReply = await deadRet;
  await tick();
  check(deadReply && deadReply.ok === 0,
        `background: host death should resolve ok:0, got ${JSON.stringify(deadReply)}`);
  check(deadResponses.length === 1 && deadResponses[0] &&
        deadResponses[0].ok === 0,
        `background: host death reply callback wrong: ${JSON.stringify(deadResponses)}`);
  check(relayWarnings.some((w) => w.includes("native host port closed") &&
                                   w.includes("native host has exited")),
        `background: no disconnect warning: ${JSON.stringify(relayWarnings)}`);

  // Missing nativeMessaging permission is an asynchronous port disconnect in
  // Chrome/Brave, not only a synchronous throw from connectNative.
  {
    const asyncWarnings = [];
    let asyncListener = null;
    const asyncRuntime = {
      lastError: undefined,
      onInstalled: { addListener: () => {} },
      onStartup: { addListener: () => {} },
      onMessage: { addListener: (fn) => { asyncListener = fn; } },
      connectNative: () => {
        let onDisc = null;
        const p = {
          postMessage: () => {
            setTimeout(() => {
              asyncRuntime.lastError = {
                message: "Specified native messaging host not found." };
              if (onDisc) onDisc();
              delete asyncRuntime.lastError;
            }, 0);
          },
          disconnect: () => {},
          onMessage: { addListener: () => {} },
          onDisconnect: { addListener: (fn) => { onDisc = fn; } },
        };
        return p;
      },
    };
    const sandbox3 = {
      setTimeout, clearTimeout,
      console: { warn: (...a) => asyncWarnings.push(a.join(" ")),
                 log: () => {}, error: () => {} },
      chrome: {
        privacy: { network: { webRTCIPHandlingPolicy: {
          get: async () => ({ value: "disable_non_proxied_udp",
                              levelOfControl: "controlled_by_this_extension" }),
          set: async () => {},
        } } },
        runtime: asyncRuntime,
      },
    };
    sandbox3.globalThis = sandbox3;
    vm.createContext(sandbox3);
    vm.runInContext(extFile("background.js.in"), sandbox3);
    await tick();
    const missing = await asyncListener({ mz: "context", host: "x.example" },
                                         {}, () => {});
    check(missing && missing.ok === 0,
          `background: missing-permission disconnect should resolve ok:0, got ${JSON.stringify(missing)}`);
    check(asyncWarnings.some((w) => w.includes("native host port closed") &&
                                       w.includes("not found")),
          `background: no missing-permission warning: ${JSON.stringify(asyncWarnings)}`);
  }
}

/* ---- content script --------------------------------------------------- */
async function testContentScript() {
  const injected = [];
  const contentWarnings = [];
  const delivered = [];
  const sandbox = {
    console: { warn: (...a) => contentWarnings.push(a.join(" ")),
               log: () => {}, error: () => {} },
    setTimeout,
    navigator: {},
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
        appendChild: (el) => {
          injected.push(el.textContent);
          vm.runInContext(el.textContent, sandbox);
        },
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
          delivered.push(msg.mz);
          check(msg.host === "bank.example",
                `content: asked wrong thing: ${JSON.stringify(msg)}`);
          const reply = msg.mz === "visit"
            ? { id: 33, ok: 1, blocked: 0, checked: 1 }
            : { id: 32, ok: 1, tz: "Europe/Berlin", locale: "de_DE.UTF-8",
                lat: "52.5200", lon: "13.4050", country: "DE" };
          if (cb) { cb(reply); return undefined; }
          return Promise.resolve(reply);
        },
      },
    },
  };
  sandbox.globalThis = sandbox;
  sandbox.window = sandbox;
  sandbox.document.defaultView = sandbox;
  // Make sendMessage callback-style (no promise) to exercise that branch.
  vm.createContext(sandbox);
  vm.runInContext(extFile("content.js.in"), sandbox);
  await tick();
  check(JSON.stringify(delivered) === JSON.stringify(["visit", "context"]),
        `content: callback mode delivered wrong times: ` +
        `${JSON.stringify(delivered)}`);
  check(injected.length === 1, `content: ${injected.length} scripts injected`);
  if (injected.length === 1) {
    const text = injected[0];
    check(text.includes('"tz":"Europe/Berlin"'), "content: tz not embedded");
    check(text.includes('"lat":52.52'), "content: lat not parsed to number");
    check(text.includes("__mzApply"), "content: apply call missing");
  }
  check(sandbox.__mzCfg && sandbox.__mzCfg.tz === "Europe/Berlin",
        "content: appended script did not execute __mzApply cfg");
  check(!contentWarnings.some((w) => w.includes("injection blocked")),
        `content: false CSP warning when script executed: ${JSON.stringify(contentWarnings)}`);
}

async function testContentCspBlocked() {
  const injected = [];
  const warnings = [];
  const sandbox = {
    console: { warn: (...a) => warnings.push(a.join(" ")),
               log: () => {}, error: () => {} },
    setTimeout,
    location: { hostname: "bank.example" },
    document: {
      createElement: () => ({ textContent: "", remove: () => {} }),
      documentElement: {
        appendChild: (el) => { injected.push(el.textContent); },
      },
      head: { appendChild: () => {} },
    },
    fetch: async () => ({ text: async () => extFile("overrides.js") }),
    chrome: { runtime: {
      getURL: (p) => "chrome-extension://x/" + p,
      sendMessage: (msg, cb) => {
        const reply = msg.mz === "visit"
          ? { id: 33, ok: 1, blocked: 0, checked: 1 }
          : { id: 32, ok: 1, tz: "Europe/Berlin" };
        if (cb) { cb(reply); return; }
        return Promise.resolve(reply);
      },
    } },
  };
  sandbox.globalThis = sandbox;
  sandbox.window = sandbox;
  sandbox.document.defaultView = sandbox; // defaultView exists but no __mzCfg
  vm.createContext(sandbox);
  vm.runInContext(extFile("content.js.in"), sandbox);
  await tick();
  check(injected.length === 1, "content CSP: script not attempted");
  check(!sandbox.__mzCfg,
        "content CSP: cfg unexpectedly set when script was blocked");
  check(warnings.some((w) => w.includes("injection blocked")),
        `content CSP: missing blocked warning: ${JSON.stringify(warnings)}`);
}

async function testContentPromiseStyle() {
  // Promise-style sendMessage success (modern Chrome/Firefox).
  const injected = [];
  let sent = 0;
  const sandbox = {
    console: { warn: () => {}, log: () => {}, error: () => {} },
    setTimeout,
    location: { hostname: "bank.example" },
    document: {
      createElement: () => ({ textContent: "", remove: () => {} }),
      documentElement: { appendChild: (el) => injected.push(el.textContent) },
      head: { appendChild: () => {} },
    },
    fetch: async () => ({ text: async () => extFile("overrides.js") }),
    chrome: { runtime: {
      getURL: (p) => "chrome-extension://x/" + p,
      sendMessage: (msg) => {
        sent++;
        return Promise.resolve(msg.mz === "visit"
          ? { id: 33, ok: 1, blocked: 0, checked: 1 }
          : { id: 32, ok: 1, tz: "Europe/Berlin", locale: "",
              lat: "52.52", lon: "13.405" });
      },
    } },
  };
  sandbox.globalThis = sandbox;
  vm.createContext(sandbox);
  vm.runInContext(extFile("content.js.in"), sandbox);
  await tick();
  check(sent === 2, `content promise: expected visit+context, got ${sent}`);
  check(injected.length === 1,
        `content promise: injected ${injected.length} scripts`);

  // Firefox rejecting promise ("no receiver") must fail closed: no injection
  // and a warning from each lookup instead of an unhandled rejection.
  const injectedRejected = [];
  const warnings = [];
  const sandbox2 = {
    console: { warn: (...a) => warnings.push(a.join(" ")),
               log: () => {}, error: () => {} },
    setTimeout,
    location: { hostname: "bank.example" },
    document: {
      createElement: () => ({ textContent: "", remove: () => {} }),
      documentElement: {
        appendChild: (el) => injectedRejected.push(el.textContent),
      },
      head: { appendChild: () => {} },
    },
    fetch: async () => ({ text: async () => extFile("overrides.js") }),
    chrome: { runtime: {
      getURL: (p) => "chrome-extension://x/" + p,
      sendMessage: () => Promise.reject(
        new Error("Could not establish connection. Receiving end does not exist.")),
    } },
  };
  sandbox2.globalThis = sandbox2;
  vm.createContext(sandbox2);
  vm.runInContext(extFile("content.js.in"), sandbox2);
  await tick();
  check(injectedRejected.length === 0,
        "content rejected promise: injected overrides anyway");
  check(warnings.some((w) => w.includes("site-visit report failed")),
        `content rejected promise: missing visit warning ${JSON.stringify(warnings)}`);
  check(warnings.some((w) => w.includes("browser-context lookup failed")),
        `content rejected promise: missing context warning ${JSON.stringify(warnings)}`);
}

async function testContentMainBridge() {
  for (const variant of [
    { name: "global", global: true, attr: null },
    { name: "DOM attribute", global: false, attr: "1" },
  ]) {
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
          getAttribute: (name) => (name === "data-mz-main" ? variant.attr : null),
        },
        head: { appendChild: () => {} },
      },
      fetch: async () => { throw new Error("fetch must not run on MAIN path"); },
      CustomEvent: class {
        constructor(type, init) { this.type = type; this.detail = init.detail; }
      },
      chrome: { runtime: {
        getURL: (fp) => "chrome-extension://x/" + fp,
        sendMessage: (msg, cb) => {
          const reply = msg.mz === "visit"
            ? { id: 33, ok: 1, blocked: 0, checked: 1 }
            : { id: 32, ok: 1, tz: "Europe/Berlin", locale: "",
                lat: "", lon: "" };
          if (cb) { cb(reply); return undefined; }
          return Promise.resolve(reply);
        },
      } },
    };
    sandbox.window = sandbox;
    sandbox.__mzMainReady = variant.global;
    sandbox.dispatchEvent = (e) => { events.push(e); return true; };
    sandbox.globalThis = sandbox;
    vm.createContext(sandbox);
    vm.runInContext(extFile("content.js.in"), sandbox);
    await tick();
    check(events.length === 1 && events[0].type === "mz:cfg" &&
          events[0].detail.tz === "Europe/Berlin",
          `content MAIN ${variant.name}: wrong bridge event ${JSON.stringify(events)}`);
    check(injected.length === 0,
          `content MAIN ${variant.name}: script element injected anyway`);
  }
}

/* Mode gating (M10.7): context mode 0 (off) and 2 (hardened-only)
 * suppress overrides entirely; mode 3 applies as before. */
async function testContentModeGate() {
  for (const mode of [0, 2]) {
    const events = [];
    const sandbox = {
      console: { warn: () => {}, log: () => {}, error: () => {} },
      setTimeout,
      location: { hostname: "bank.example",
                  href: "https://bank.example/" },
      document: {
        createElement: () => ({ textContent: "", remove: () => {} }),
        documentElement: { appendChild: () => {}, getAttribute: () => "1" },
        head: { appendChild: () => {} },
      },
      fetch: async () => { throw new Error("must not fetch when gated"); },
      CustomEvent: class {
        constructor(type, init) { this.type = type; this.detail = init.detail; }
      },
      chrome: {
        runtime: {
          getURL: (fp) => "chrome-extension://x/" + fp,
          sendMessage: (msg, cb) => {
            const reply = msg.mz === "visit"
              ? { id: 33, ok: 1, blocked: 0, checked: 1 }
              : { id: 32, ok: 1, tz: "Europe/Berlin", locale: "",
                  lat: "", lon: "", seed: 7, mode };
            if (cb) { cb(reply); return undefined; }
            return Promise.resolve(reply);
          },
        },
      },
    };
    sandbox.window = sandbox;
    sandbox.__mzMainReady = true;
    sandbox.dispatchEvent = (e) => { events.push(e); return true; };
    sandbox.globalThis = sandbox;
    vm.createContext(sandbox);
    vm.runInContext(extFile("content.js.in"), sandbox);
    await tick();
    check(events.length === 0,
          `content mode ${mode}: overrides dispatched despite gate`);
  }
}

/* ---- page-world overrides ---------------------------------------------- */
function testOverrides() {
  const navProto = {};
  for (const [key, value] of [["language", "en-US"],
                              ["languages", ["en-US"]],
                              ["geolocation", undefined]]) {
    Object.defineProperty(navProto, key, {
      get: () => value, configurable: true,
    });
  }
  const sandbox = {
    console,
    navigator: Object.create(navProto),
  };
  sandbox.window = sandbox;
  vm.createContext(sandbox);
  vm.runInContext(extFile("overrides.js"), sandbox);
  check(typeof sandbox.__mzApply === "function", "overrides: __mzApply missing");

  // Expected hour from the real clock outside the sandbox (the sandbox
  // Date is the fake one by the time we compare). Bracket each sample with
  // before/after readings so an hour rollover mid-check cannot fail it.
  const berlinHourAt = (ms) => Number(new Intl.DateTimeFormat("en-US", {
    timeZone: "Europe/Berlin", hour: "numeric", hourCycle: "h23",
  }).formatToParts(new Date(ms)).find((p) => p.type === "hour").value);
  const berlinHourNow = () => berlinHourAt(Date.now());

  sandbox.__mzApply({ tz: "Europe/Berlin", locale: "de_DE.UTF-8",
                      lat: 52.52, lon: 13.405 });

  check(sandbox.navigator.language === "de-DE" &&
        Object.prototype.hasOwnProperty.call(sandbox.navigator, "language"),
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

  // BUG-063: Date() call form stays callable and renders the target zone.
  const calledBeforeHour = berlinHourNow();
  const called = sandbox.Date();
  const calledAfterHour = berlinHourNow();
  check(typeof called === "string",
        `overrides: Date() returned ${typeof called}`);
  const calledMatch = /(\d{2}):\d{2}:\d{2} GMT[+-]\d{4} \(/.exec(
    typeof called === "string" ? called : "");
  check(calledMatch &&
        (Number(calledMatch[1]) === calledBeforeHour ||
         Number(calledMatch[1]) === calledAfterHour),
        `overrides: Date() not in target zone: ${called}`);
  check(typeof sandbox.Date(0) === "string",
        "overrides: Date(0) call form did not return a string");
  check(new sandbox.Date(0).getTime() === 0,
        "overrides: new Date(0) did not keep its instant");
  check(sandbox.Date.UTC(2026, 0, 15, 12, 0, 0) ===
        Date.UTC(2026, 0, 15, 12, 0, 0),
        "overrides: Date.UTC static missing or wrong");
  check(typeof sandbox.Date.parse === "function",
        "overrides: Date.parse static missing");

  const fakeHourBefore = berlinHourNow();
  const hourViaFakeDate = new sandbox.Date().getHours();
  const fakeHourAfter = berlinHourNow();
  check(hourViaFakeDate === fakeHourBefore ||
        hourViaFakeDate === fakeHourAfter,
        `overrides: FakeDate hour ${hourViaFakeDate} != Berlin ` +
        `${fakeHourBefore}/${fakeHourAfter}`);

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
    check(new sandbox.Date(NaN).toString() === "Invalid Date",
          "overrides: Invalid Date handling broken");
  }

  // BUG-064: explicit timeZone wins and native default fields are kept for
  // all three toLocale* methods, including at a UTC/Berlin day boundary.
  {
    const boundary = Date.UTC(2026, 0, 15, 23, 30, 0);
    const b = new sandbox.Date(boundary);
    const realB = new Date(boundary);
    for (const method of ["toLocaleString", "toLocaleDateString",
                          "toLocaleTimeString"]) {
      check(b[method]("en-US", { timeZone: "UTC" }) ===
            realB[method]("en-US", { timeZone: "UTC" }),
            `overrides: ${method} explicit UTC mismatch: ` +
            `${b[method]("en-US", { timeZone: "UTC" })}`);
      check(b[method]("en-US", { timeZone: "Europe/Berlin" }) ===
            realB[method]("en-US", { timeZone: "Europe/Berlin" }),
            `overrides: ${method} explicit Berlin mismatch: ` +
            `${b[method]("en-US", { timeZone: "Europe/Berlin" })}`);
      check(b[method]("en-US") ===
            realB[method]("en-US", { timeZone: "Europe/Berlin" }),
            `overrides: ${method} default zone mismatch: ` +
            `${b[method]("en-US")}`);
    }
    check(b.toLocaleDateString("en-US", { timeZone: "UTC" }) === "1/15/2026",
          `overrides: explicit UTC date overridden: ` +
          `${b.toLocaleDateString("en-US", { timeZone: "UTC" })}`);
    check(b.toLocaleTimeString("en-US", { timeZone: "UTC" }) === "11:30:00 PM",
          `overrides: explicit UTC time overridden: ` +
          `${b.toLocaleTimeString("en-US", { timeZone: "UTC" })}`);
    check(b.toLocaleString("en-US", { timeZone: "UTC" }).includes("11:30:00"),
          `overrides: toLocaleString dropped time: ` +
          `${b.toLocaleString("en-US", { timeZone: "UTC" })}`);
    for (const method of ["toLocaleString", "toLocaleDateString",
                          "toLocaleTimeString"]) {
      check(b[method]() === b[method]("de-DE"),
            `overrides: ${method} omitted locales ignored profile locale: ` +
            `${b[method]()}`);
      check(b[method](undefined, { timeZone: "UTC" }) ===
            b[method]("de-DE", { timeZone: "UTC" }),
            `overrides: ${method} omitted locales with explicit options: ` +
            `${b[method](undefined, { timeZone: "UTC" })}`);
    }
  }

  const tzDefault = vm.runInContext(
    "new Intl.DateTimeFormat().resolvedOptions().timeZone", sandbox);
  check(tzDefault === "Europe/Berlin",
        `overrides: Intl default tz=${tzDefault}`);
  const localeDefault = vm.runInContext(
    "new Intl.NumberFormat().resolvedOptions().locale", sandbox);
  check(localeDefault.startsWith("de"),
        `overrides: Intl default locale=${localeDefault}`);

  // Fingerprint consistency (M10.6): seeded canvas/audio perturbation,
  // screen coherence and UA version pinning, stable across "sessions"
  // (fresh sandbox, same seed, same presentation).
  {
    const makeFpSandbox = () => {
      class FakeCtx {
        constructor(owner) { this._owner = owner; }
        getImageData(x, y, w, h) {
          return { width: w, height: h,
                   data: new Uint8ClampedArray(w * h * 4).fill(128) };
        }
        drawImage(source) {
          if (source && source._tainted)
            throw new Error("SecurityError: tainted canvas");
        }
        putImageData(img) { this._img = img; }
      }
      class FakeCanvas {
        constructor() {
          this.width = 4;
          this.height = 4;
          this._id = (FakeCanvas._n = (FakeCanvas._n || 0) + 1);
          this._ctx = new FakeCtx(this);
        }
        getContext() { return this._ctx; }
        toDataURL() { return "url-" + this._id; }
        toBlob(cb) { cb({}); }
      }
      class FakeAudioBuffer {
        constructor() { this._d = new Float32Array([0.25, 0.25, 0.25, 0.25]); }
        getChannelData() { return this._d; }
        copyFromChannel(target) { target.set(this._d); }
      }
      const screenProto = {};
      for (const k of ["width", "height", "availWidth", "availHeight",
                       "colorDepth", "pixelDepth"]) {
        Object.defineProperty(screenProto, k, {
          get: () => k === "colorDepth" || k === "pixelDepth" ? 32 : 1024,
          configurable: true,
        });
      }
      const navProto = {};
      Object.defineProperty(navProto, "userAgent", {
        get: () => "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 " +
                   "(KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36",
        configurable: true,
      });
      const sb = {
        console,
        HTMLCanvasElement: FakeCanvas,
        CanvasRenderingContext2D: FakeCtx,
        AudioBuffer: FakeAudioBuffer,
        screen: Object.create(screenProto),
        navigator: Object.create(navProto),
        document: { createElement: () => new FakeCanvas() },
      };
      sb.window = sb;
      vm.createContext(sb);
      vm.runInContext(extFile("overrides.js"), sb);
      return { sb, FakeCanvas, FakeAudioBuffer };
    };

    const a = makeFpSandbox();
    a.sb.__mzApply({ tz: "", locale: "", lat: null, lon: null, seed: 99991 });
    check([1920, 1536, 2560, 1366, 1440, 1680].includes(a.sb.screen.width),
          `fp: screen width ${a.sb.screen.width} not a listed resolution`);
    check(a.sb.screen.colorDepth === 24, "fp: colorDepth not 24");
    check([1, 1.25, 1.5].includes(a.sb.devicePixelRatio),
          `fp: devicePixelRatio ${a.sb.devicePixelRatio}`);
    check(a.sb.navigator.userAgent.includes("Chrome/121.0.0.0") &&
          a.sb.navigator.userAgent.includes("X11; Linux x86_64"),
          `fp: UA not version-pinned in family: ${a.sb.navigator.userAgent}`);

    const canvas = new a.FakeCanvas();
    const img1 = canvas.getContext().getImageData(0, 0, 4, 4);
    const img2 = canvas.getContext().getImageData(0, 0, 4, 4);
    check(!img1.data.every((v) => v === 128),
          "fp: canvas readback not perturbed");
    check(img1.data.every((v, i) => v === img2.data[i]),
          "fp: canvas perturbation not deterministic");
    check(canvas.toDataURL() !== "url-" + canvas._id,
          "fp: toDataURL did not go through a perturbed copy");
    check(Object.prototype.hasOwnProperty.call(a.sb.screen, "width") &&
          Object.prototype.hasOwnProperty.call(a.sb.navigator, "userAgent"),
          "fp: overrides were not defined as own properties over prototypes");
    const tainted = new a.FakeCanvas();
    tainted._tainted = true;
    check(tainted.toDataURL() === "url-" + tainted._id,
          "fp: tainted canvas toDataURL did not fall back to original");

    const buf = new a.FakeAudioBuffer();
    const d1 = buf.getChannelData(0);
    check(d1.some((v) => v !== 0.25), "fp: audio buffer not perturbed");
    const firstVals = Array.from(d1);
    const d2 = buf.getChannelData(0);
    check(d2.every((v, i) => v === firstVals[i]),
          "fp: audio perturbation accumulated on re-read");

    // Same seed in a fresh "session" presents identically.
    const b = makeFpSandbox();
    b.sb.__mzApply({ tz: "", locale: "", lat: null, lon: null, seed: 99991 });
    check(b.sb.screen.width === a.sb.screen.width &&
          b.sb.navigator.userAgent === a.sb.navigator.userAgent,
          "fp: same seed presented differently across sessions");
    const imgB = new b.FakeCanvas().getContext().getImageData(0, 0, 4, 4);
    check(imgB.data.every((v, i) => v === img1.data[i]),
          "fp: canvas noise differs across sessions for same seed");
  }

  // The generated MAIN-world file (overrides core + bridge) must listen
  // for the mz:cfg event and apply the config it carries. Compare it against
  // the current source core and CMake bridge so a stale generated copy cannot
  // satisfy the test.
  const mainPath = path.join(__dirname, "..", "extension", "chromium",
                             "overrides-main.js");
  const cmakeText = fs.readFileSync(
    path.join(__dirname, "..", "CMakeLists.txt"), "utf8");
  const bridgeOpen = "set(MZ_OVERRIDES_MAIN_BRIDGE [=[";
  const bridgeClose = "]=])";
  const bridgeAt = cmakeText.indexOf(bridgeOpen);
  const bridgeEnd = bridgeAt < 0 ? -1 :
    cmakeText.indexOf(bridgeClose, bridgeAt + bridgeOpen.length);
  const bridge = bridgeAt >= 0 && bridgeEnd >= 0
    ? cmakeText.slice(bridgeAt + bridgeOpen.length, bridgeEnd)
        .replace(/^\n/, "")
    : "";
  const mainManifest = extJson("manifest.chromium.json.in");
  const scripts = Array.isArray(mainManifest.content_scripts)
    ? mainManifest.content_scripts : [];
  check(scripts.some((cs) => cs && cs.world === "MAIN" &&
        Array.isArray(cs.js) && cs.js.includes("overrides-main.js")),
        "manifest: chromium lacks MAIN world overrides-main.js content script");
  if (!fs.existsSync(mainPath)) {
    check(false, "overrides-main.js missing (run cmake configure first)");
  } else {
    const mainSource = fs.readFileSync(mainPath, "utf8");
    check(bridge.length > 0 &&
          mainSource === extFile("overrides.js") + bridge,
          "bridge: overrides-main.js is stale or differs from " +
          "overrides.js + CMake bridge");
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
    vm.runInContext(mainSource, sandbox3);
    check(sandbox3.__mzMainReady === true, "bridge: __mzMainReady not set");
    check(markerAttrs["data-mz-main"] === "1",
          "bridge: DOM marker attribute not set (isolated world cannot see globals)");
    check(typeof listeners["mz:cfg"] === "function", "bridge: no mz:cfg listener");
    listeners["mz:cfg"]({ detail: { tz: "Europe/Berlin",
                                     locale: "de_DE.UTF-8",
                                     lat: 52.52, lon: 13.405 } });
    check(sandbox3.navigator.language === "de-DE",
          "bridge: config from event not applied");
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
  await testContentCspBlocked();
  await testContentPromiseStyle();
  await testContentMainBridge();
  await testContentModeGate();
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
