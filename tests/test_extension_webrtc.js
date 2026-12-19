/* WebRTC policy (M10.2): runs the real extension/background.js.in in a vm
 * sandbox against stubbed browser/chrome privacy APIs and checks that it
 * sets webRTCIPHandlingPolicy to disable_non_proxied_udp and verifies the
 * value stuck. Run with node (registered in CTest when node is found). */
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

/* A stub setting object modelled on the real BrowserSetting: get() returns
 * {value, levelOfControl}; set() updates value only when controllable. */
function makeSetting(initialValue, levelOfControl, calls) {
  let value = initialValue;
  return {
    get: async () => {
      calls.push(["get"]);
      return { value, levelOfControl };
    },
    set: async (arg) => {
      calls.push(["set", arg.value]);
      if (levelOfControl === "controllable_by_this_extension" ||
          levelOfControl === "controlled_by_this_extension") {
        value = arg.value;
      }
      return undefined;
    },
  };
}

function loadExtension(namespace, setting, warnings, modeReply) {
  const listeners = {};
  const fakePort = {
    postMessage: () => {
      setTimeout(() => {
        if (fakePort._onMsg) fakePort._onMsg(
          modeReply || { id: 34, ok: 1, mode: 3 });
      }, 0);
    },
    disconnect: () => {},
    onMessage: { addListener: (fn) => { fakePort._onMsg = fn; } },
    onDisconnect: { addListener: (fn) => { fakePort.onDisconnectFn = fn; } },
  };
  const sandbox = {
    setTimeout, clearTimeout,
    console: {
      warn: (...args) => warnings.push(args.join(" ")),
      log: (...args) => warnings.push(args.join(" ")),
      error: (...args) => warnings.push(args.join(" ")),
    },
  };
  sandbox[namespace] = {
    privacy: { network: { webRTCIPHandlingPolicy: setting } },
    runtime: {
      onInstalled: { addListener: (fn) => { listeners.installed = fn; } },
      onStartup: { addListener: (fn) => { listeners.startup = fn; } },
      connectNative: () => fakePort,
    },
  };
  sandbox.globalThis = sandbox;
  const source = fs.readFileSync(
    path.join(__dirname, "..", "extension", "background.js.in"), "utf8");
  vm.createContext(sandbox);
  vm.runInContext(source, sandbox, { filename: "background.js" });
  return listeners;
}

const tick = () => new Promise((resolve) => setTimeout(resolve, 20));

(async () => {
  // Chromium-style chrome.* namespace, policy currently "default".
  {
    const calls = [];
    const warnings = [];
    const setting = makeSetting("default", "controllable_by_this_extension", calls);
    const listeners = loadExtension("chrome", setting, warnings);
    await tick();
    check(JSON.stringify(calls) === JSON.stringify(
      [["get"], ["set", "disable_non_proxied_udp"], ["get"]]),
      `chrome: expected get/set/get, got ${JSON.stringify(calls)}`);
    check(warnings.length === 0, `chrome: unexpected warnings ${warnings}`);

    // Re-applying when already set must not call set() again.
    calls.length = 0;
    listeners.startup();
    await tick();
    check(!calls.some(([op]) => op === "set"),
      `chrome: redundant set() on startup re-apply, got ${JSON.stringify(calls)}`);
  }

  // Firefox-style browser.* namespace, already controlled by this extension.
  {
    const calls = [];
    const warnings = [];
    const setting = makeSetting("disable_non_proxied_udp",
                                "controlled_by_this_extension", calls);
    loadExtension("browser", setting, warnings);
    await tick();
    check(JSON.stringify(calls) === JSON.stringify([["get"], ["get"]]),
      `browser: expected get/get, got ${JSON.stringify(calls)}`);
    check(warnings.length === 0, `browser: unexpected warnings ${warnings}`);
  }

  // Controlled by someone else: must not attempt set(), must warn.
  {
    const calls = [];
    const warnings = [];
    const setting = makeSetting("default", "controlled_by_other_extension", calls);
    loadExtension("browser", setting, warnings);
    await tick();
    check(!calls.some(([op]) => op === "set"),
      `uncontrollable: set() attempted, got ${JSON.stringify(calls)}`);
    check(warnings.some((w) => w.includes("not controllable")),
      `uncontrollable: expected warning, got ${JSON.stringify(warnings)}`);
  }

  // Browser mode off (M10.7): the policy must NOT be applied.
  {
    const calls = [];
    const warnings = [];
    const setting = makeSetting("default", "controllable_by_this_extension", calls);
    loadExtension("chrome", setting, warnings, { id: 34, ok: 1, mode: 0 });
    await tick();
    check(!calls.some(([op]) => op === "set"),
      `mode off: set() attempted, got ${JSON.stringify(calls)}`);
    check(warnings.some((w) => w.includes("browser mode off")),
      `mode off: no skip notice: ${JSON.stringify(warnings)}`);
  }

  // BUG-067: a browser-context mode change re-applies WebRTC policy live
  // (off -> on), and turning off logs that the browser setting persists.
  {
    const calls = [];
    const warnings = [];
    const setting = makeSetting("default", "controllable_by_this_extension",
                                calls);
    let mode = 0;
    let messageListener = null;
    const fakePort = {
      postMessage: (msg) => {
        const reply = msg.cmd === "browser-context"
          ? { id: 32, ok: 1, tz: "Europe/Berlin", locale: "", mode }
          : { id: 34, ok: 1, mode };
        setTimeout(() => {
          if (fakePort._onMsg) fakePort._onMsg(reply);
        }, 0);
      },
      disconnect: () => {},
      onMessage: { addListener: (fn) => { fakePort._onMsg = fn; } },
      onDisconnect: { addListener: (fn) => { fakePort.onDisconnectFn = fn; } },
    };
    const sandbox = {
      setTimeout, clearTimeout,
      console: {
        warn: (...a) => warnings.push(a.join(" ")),
        log: (...a) => warnings.push(a.join(" ")),
        error: (...a) => warnings.push(a.join(" ")),
      },
      chrome: {
        privacy: { network: { webRTCIPHandlingPolicy: setting } },
        runtime: {
          onInstalled: { addListener: () => {} },
          onStartup: { addListener: () => {} },
          onMessage: { addListener: (fn) => { messageListener = fn; } },
          connectNative: () => fakePort,
        },
      },
    };
    sandbox.globalThis = sandbox;
    vm.createContext(sandbox);
    vm.runInContext(fs.readFileSync(
      path.join(__dirname, "..", "extension", "background.js.in"), "utf8"),
      sandbox, { filename: "background.js" });
    await tick();
    check(!calls.some(([op]) => op === "set"),
          `mode toggle: set while off: ${JSON.stringify(calls)}`);
    mode = 1;
    await messageListener({ mz: "context", host: "toggle.example" }, {},
                          () => {});
    await tick();
    check(calls.some(([op, v]) => op === "set" &&
                       v === "disable_non_proxied_udp"),
          `mode toggle: off->on did not apply: ${JSON.stringify(calls)}`);
    const setCount = calls.filter(([op]) => op === "set").length;
    mode = 0;
    await messageListener({ mz: "context", host: "toggle.example" }, {},
                          () => {});
    await tick();
    check(calls.filter(([op]) => op === "set").length === setCount,
          `mode toggle: turn off changed policy: ${JSON.stringify(calls)}`);
    check(warnings.some((w) => w.includes("left in place")),
          `mode toggle: no turn-off note: ${JSON.stringify(warnings)}`);
  }

  // BUG-067 retry: a failed non-zero apply stays pending; a later context
  // reply for the same mode retries, and a successful apply does not redo.
  {
    const warnings = [];
    const calls = [];
    let failSet = true;
    let setCount = 0;
    let mode = 0;
    let messageListener = null;
    let value = "default";
    const setting = {
      get: async () => {
        calls.push(["get"]);
        return { value, levelOfControl: "controllable_by_this_extension" };
      },
      set: async (arg) => {
        calls.push(["set", arg.value]);
        setCount++;
        if (failSet) {
          failSet = false;
          throw new Error("transient set failure");
        }
        value = arg.value;
      },
    };
    function openPort() {
      const p = {
        postMessage: (msg) => {
          const reply = msg.cmd === "browser-context"
            ? { id: 32, ok: 1, tz: "Europe/Berlin", locale: "", mode }
            : { id: 34, ok: 1, mode };
          setTimeout(() => { if (p.onMsg) p.onMsg(reply); }, 0);
        },
        disconnect: () => {},
        onMessage: { addListener: (fn) => { p.onMsg = fn; } },
        onDisconnect: { addListener: (fn) => { p.onDisconnectFn = fn; } },
      };
      return p;
    }
    const sandbox = {
      setTimeout, clearTimeout,
      console: {
        warn: (...a) => warnings.push(a.join(" ")),
        log: (...a) => warnings.push(a.join(" ")),
        error: (...a) => warnings.push(a.join(" ")),
      },
      chrome: {
        privacy: { network: { webRTCIPHandlingPolicy: setting } },
        runtime: {
          onInstalled: { addListener: () => {} },
          onStartup: { addListener: () => {} },
          onMessage: { addListener: (fn) => { messageListener = fn; } },
          connectNative: () => openPort(),
        },
      },
    };
    sandbox.globalThis = sandbox;
    vm.createContext(sandbox);
    vm.runInContext(fs.readFileSync(
      path.join(__dirname, "..", "extension", "background.js.in"), "utf8"),
      sandbox, { filename: "background.js" });
    await tick();
    mode = 1;
    await messageListener({ mz: "context", host: "retry.example" }, {},
                          () => {});
    await tick();
    check(setCount === 1 && warnings.some((w) => w.includes("re-apply failed")),
          `retry: first failed apply not attempted/logged: ` +
          `setCount=${setCount} warnings=${JSON.stringify(warnings)}`);
    const callsAfterFail = calls.length;
    await messageListener({ mz: "context", host: "retry.example" }, {},
                          () => {});
    await tick();
    check(setCount === 2 && value === "disable_non_proxied_udp",
          `retry: second same-mode reply did not apply: ` +
          `setCount=${setCount} value=${value}`);
    check(calls.length > callsAfterFail,
          `retry: retry made no policy calls`);
    const callsAfterSuccess = calls.length;
    await messageListener({ mz: "context", host: "retry.example" }, {},
                          () => {});
    await tick();
    check(calls.length === callsAfterSuccess && setCount === 2,
          `retry: successful mode re-applied redundantly: ` +
          `calls=${JSON.stringify(calls)}`);
  }

  // BUG-069: a silent native port settles {ok:0} after the bounded timeout
  // and disconnects instead of hanging forever.
  {
    const warnings = [];
    const calls = [];
    const setting = makeSetting("default", "controllable_by_this_extension",
                                calls);
    let messageListener = null;
    let disconnects = 0;
    const timers = [];
    let nextTimer = 1;
    const fakePort = {
      postMessage: () => {},
      disconnect: () => { disconnects++; },
      onMessage: { addListener: () => {} },
      onDisconnect: { addListener: (fn) => { fakePort.onDisconnectFn = fn; } },
    };
    const fakeSetTimeout = (fn, ms) => {
      const id = nextTimer++;
      timers.push({ id, fn, ms, cleared: false });
      return id;
    };
    const fakeClearTimeout = (id) => {
      const t = timers.find((x) => x.id === id);
      if (t) t.cleared = true;
    };
    const sandbox = {
      setTimeout: fakeSetTimeout, clearTimeout: fakeClearTimeout,
      console: {
        warn: (...a) => warnings.push(a.join(" ")),
        log: (...a) => warnings.push(a.join(" ")),
        error: (...a) => warnings.push(a.join(" ")),
      },
      chrome: {
        privacy: { network: { webRTCIPHandlingPolicy: setting } },
        runtime: {
          onInstalled: { addListener: () => {} },
          onStartup: { addListener: () => {} },
          onMessage: { addListener: (fn) => { messageListener = fn; } },
          connectNative: () => fakePort,
        },
      },
    };
    sandbox.globalThis = sandbox;
    vm.createContext(sandbox);
    vm.runInContext(fs.readFileSync(
      path.join(__dirname, "..", "extension", "background.js.in"), "utf8"),
      sandbox, { filename: "background.js" });
    const ret = messageListener({ mz: "context", host: "slow.example" }, {},
                                 () => {});
    const pending = timers.filter((t) => !t.cleared);
    check(pending.length >= 2 && pending.every((t) => t.ms === 5000),
          `timeout: expected pending 5s timers, got ${JSON.stringify(
            pending.map((t) => t.ms))}`);
    for (const t of pending) {
      if (!t.cleared) t.fn();
    }
    const reply = await ret;
    check(reply && reply.ok === 0,
          `timeout: expected ok:0, got ${JSON.stringify(reply)}`);
    check(warnings.some((w) => w.includes("timed out")),
          `timeout: no timeout warning: ${JSON.stringify(warnings)}`);
    check(disconnects >= 2,
          `timeout: port not disconnected: ${disconnects}`);
  }

  // A rejecting BrowserSetting.get() must be caught/logged, not an unhandled
  // rejection that takes down the background context.
  {
    const warnings = [];
    const setting = {
      get: async () => { throw new Error("privacy API failed"); },
      set: async () => {},
    };
    loadExtension("chrome", setting, warnings);
    await tick();
    check(warnings.some((w) => w.includes("re-apply failed")),
          `setting reject: missing failure warning: ${JSON.stringify(warnings)}`);
  }

  if (failures > 0) {
    console.error(`extension webrtc: ${failures} check(s) failed`);
    process.exit(1);
  }
  console.log("extension webrtc: all checks passed");
})().catch((err) => {
  console.error(err);
  process.exit(1);
});
