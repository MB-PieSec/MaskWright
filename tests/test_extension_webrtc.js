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
    onDisconnect: { addListener: () => {} },
  };
  const sandbox = {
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

  if (failures > 0) {
    console.error(`extension webrtc: ${failures} check(s) failed`);
    process.exit(1);
  }
  console.log("extension webrtc: all checks passed");
})().catch((err) => {
  console.error(err);
  process.exit(1);
});
