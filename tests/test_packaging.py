#!/usr/bin/env python3
"""Packaging generation checks (Batch B): the generated systemd unit, the
CPack DEB metadata and the maintainer script must match what the daemon
and the install actually need.

Usage: test_packaging.py <build-dir>
Exits nonzero with FAIL lines when a check does not hold.
"""
import base64
import hashlib
import json
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

failures = 0


def check(cond, label):
    global failures
    if not cond:
        failures += 1
        print(f"FAIL: {label}")


def cmd_order(text):
    # Line-anchored command order (BUG-117): a comment mentioning
    # daemon-reload must not satisfy the upgrade-path order check.
    reload_m = re.search(r"^\s*systemctl daemon-reload\b", text, re.M)
    restart_m = re.search(r"^\s*systemctl try-restart\b", text, re.M)
    return (reload_m is not None and restart_m is not None
            and restart_m.start() > reload_m.start())


def main():
    if len(sys.argv) != 2:
        print("usage: test_packaging.py <build-dir>")
        return 2
    build = pathlib.Path(sys.argv[1])

    unit_path = build / "steadipie.service"
    check(unit_path.exists(), f"generated unit missing: {unit_path}")
    unit = unit_path.read_text() if unit_path.exists() else ""

    # BUG-073: MW_DAEMON_ARGS must survive configure_file (@ONLY) and use
    # the unbraced systemd form so it word-splits into separate argv words.
    check(re.search(r"^ExecStart=.*--kill-switch \$MW_DAEMON_ARGS$",
                    unit, re.M) is not None,
          "unit ExecStart must retain unbraced $MW_DAEMON_ARGS")
    check("--kill-switch ${" not in unit,
          "unit ExecStart must not contain braced ${MW_DAEMON_ARGS}")
    check("ExecStart=" in unit and "--kill-switch \n" not in unit
          and not unit.rstrip().endswith("--kill-switch"),
          "unit ExecStart must not end at bare --kill-switch")

    # BUG-074: the daemon must be able to write its state directory and
    # the /etc files DNS takeover edits under the sandbox. Directive-line
    # regexes, so a comment mentioning the value cannot satisfy them.
    check(re.search(r"^StateDirectory=steadipie$", unit, re.M) is not None,
          "unit must declare StateDirectory=steadipie")
    check(re.search(r"^ProtectSystem=full$", unit, re.M) is not None,
          "unit must declare ProtectSystem=full (approved tradeoff)")

    # BUG-021 (Batch A, must not regress): socket group wiring.
    check("Group=" in unit, "unit must set Group= for the socket group")
    # Batch A rework (BUG-110): runtime dir must not be group-writable,
    # or any group member can replace the daemon socket.
    check("RuntimeDirectoryMode=0750" in unit,
          "unit RuntimeDirectoryMode must be 0750 (not group-writable)")

    # BUG-075: DEB metadata must declare runtime dependencies.
    cpack_path = build / "CPackConfig.cmake"
    check(cpack_path.exists(), f"CPackConfig missing: {cpack_path}")
    cpack = cpack_path.read_text() if cpack_path.exists() else ""
    for lib in ("libcurl4", "libssl3", "libsodium23", "libmaxminddb0",
                "libx11-6"):
        check(f"CPACK_DEBIAN_PACKAGE_DEPENDS" in cpack and lib in cpack,
              f"CPack DEB Depends must include {lib}")
    check('CPACK_DEBIAN_PACKAGE_SECTION "net"' in cpack,
          "CPack DEB Section must be net")

    # BUG-106 (Batch B half): postinst creates the group via sysusers and
    # restarts an already-running service; it must never enable/start a
    # fresh install (installing the package must not arm anything).
    postinst_path = build / "postinst"
    check(postinst_path.exists(), f"generated postinst missing: {postinst_path}")
    postinst = postinst_path.read_text() if postinst_path.exists() else ""
    check("systemd-sysusers" in postinst,
          "postinst must run systemd-sysusers for the socket group")
    check(cmd_order(postinst),
          "postinst must daemon-reload before try-restart (upgrade path)")
    check("systemctl enable" not in postinst
          and "systemctl start" not in postinst,
          "postinst must not enable/start the service on install")
    if postinst_path.exists():
        mode = postinst_path.stat().st_mode
        check(mode & 0o111, "generated postinst must be executable")

    repo = pathlib.Path(__file__).resolve().parents[1]

    # BUG-022: background.js configure_file must use @ONLY so JS template
    # literals survive in the generated browser copies.
    for browser in ("chromium", "firefox"):
        bg_path = build / "extension" / browser / "background.js"
        check(bg_path.exists(), f"generated background missing: {bg_path}")
        bg = bg_path.read_text() if bg_path.exists() else ""
        for literal in ("${current.levelOfControl}", "${current.value}",
                        "${applied.value}"):
            check(literal in bg,
                  f"{browser} background lost JS template literal {literal}")
        check("(levelOfControl=, value=)" not in bg,
              f"{browser} background has blanked template literal")

    # BUG-076: Chromium extension key must derive the native-manifest origin.
    derived_chromium_id = None
    chromium_manifest_path = build / "extension" / "chromium" / "manifest.json"
    check(chromium_manifest_path.exists(),
          f"generated Chromium manifest missing: {chromium_manifest_path}")
    if chromium_manifest_path.exists():
        try:
            cm = json.loads(chromium_manifest_path.read_text())
            key = cm.get("key", "")
            der = base64.b64decode(key, validate=True)
            digest = hashlib.sha256(der).digest()[:16]
            derived_chromium_id = "".join(
                chr(ord("a") + (b >> 4)) + chr(ord("a") + (b & 15))
                for b in digest)
        except Exception as exc:  # noqa: BLE001 - test reports failure
            check(False, f"Chromium manifest key invalid: {exc}")
    check(derived_chromium_id is not None and
          derived_chromium_id != "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
          "Chromium extension id must derive from a fixed non-placeholder key")
    native_chromium_path = (build / "steadipie-native-host.chromium.json")
    check(native_chromium_path.exists(),
          f"generated Chromium native manifest missing: "
          f"{native_chromium_path}")
    if native_chromium_path.exists() and derived_chromium_id:
        try:
            nm = json.loads(native_chromium_path.read_text())
            expected = f"chrome-extension://{derived_chromium_id}/"
            check(nm.get("allowed_origins") == [expected],
                  "Chromium native manifest origin must match key-derived id "
                  f"({nm.get('allowed_origins')} != [{expected}])")
        except Exception as exc:  # noqa: BLE001
            check(False, f"Chromium native manifest invalid JSON: {exc}")

    # BUG-077: desktop entry and icon.
    desktop_path = build / "steadipie.desktop"
    check(desktop_path.exists(), f"generated desktop entry missing: {desktop_path}")
    desktop_text = desktop_path.read_text() if desktop_path.exists() else ""
    for line in ("Type=Application", "Name=SteadiPie", "Exec=steadipie",
                 "TryExec=steadipie", "Icon=steadipie", "Terminal=false",
                 "Categories=Network;Security;Utility;"):
        check(re.search(rf"^{re.escape(line)}$", desktop_text, re.M) is not None,
              f"desktop entry missing {line}")
    icon_path = repo / "packaging" / "desktop" / "icon.svg"
    check(icon_path.exists(), f"icon asset missing: {icon_path}")
    if icon_path.exists():
        icon = icon_path.read_text()
        check(icon.lstrip().startswith("<svg") and "</svg>" in icon,
              "icon asset must be a valid SVG document")

    # BUG-080: logrotate snippet for the append-only daemon event log.
    logrotate_path = build / "steadipie.logrotate"
    check(logrotate_path.exists(),
          f"generated logrotate snippet missing: {logrotate_path}")
    logrotate_text = logrotate_path.read_text() if logrotate_path.exists() else ""
    for needle in ("/var/log/steadipie/events.log", "weekly", "rotate 8",
                   "missingok", "notifempty", "compress", "delaycompress",
                   "copytruncate", "su root root"):
        check(needle in logrotate_text,
              f"logrotate snippet missing {needle}")

    # BUG-113/BUG-116: inspect the actual .deb from a built tree. A cpack
    # or dpkg-deb failure is a test failure, never a skip; stale debs are
    # deleted first so they cannot pass in place of a fresh one.
    deb = None
    if (build / "steadipie-daemon").exists():
        check(shutil.which("cpack") is not None,
              "cpack required when daemon is built (deb checks must not skip)")
        check(shutil.which("dpkg-deb") is not None,
              "dpkg-deb required when daemon is built (deb checks must not skip)")
        for stale in build.glob("*.deb"):
            stale.unlink()
        if shutil.which("cpack"):
            run = subprocess.run(["cpack", "-G", "DEB"], cwd=build,
                                 capture_output=True, text=True, timeout=300)
            check(run.returncode == 0,
                  f"cpack DEB generation must succeed (rc={run.returncode})")
        deb_files = sorted(build.glob("*.deb"))
        check(len(deb_files) >= 1,
              "cpack must produce a .deb when daemon is built")
        if deb_files:
            deb = str(deb_files[0])
    if deb is not None:
        out = subprocess.run(["dpkg-deb", "-f", deb], capture_output=True,
                             text=True)
        check(out.returncode == 0,
              f"dpkg-deb -f must succeed (rc={out.returncode})")
        check("Depends:" in out.stdout and "libcurl4" in out.stdout
              and "libsodium23" in out.stdout
              and "libmaxminddb0" in out.stdout,
              "deb Depends must declare the runtime libraries")
        check(re.search(r"^Section: net$", out.stdout, re.M) is not None,
              "deb Section must be net")
        check(re.search(r"^Maintainer: .+ <[^>]+>$", out.stdout, re.M)
              is not None,
              "deb Maintainer must be 'Name <email>'")
        with tempfile.TemporaryDirectory() as td:
            ctl = pathlib.Path(td) / "ctl"
            ext = subprocess.run(["dpkg-deb", "-e", deb, str(ctl)],
                                 capture_output=True, text=True)
            check(ext.returncode == 0,
                  f"dpkg-deb -e must succeed (rc={ext.returncode})")
            packaged = ctl / "postinst"
            check(packaged.exists(),
                  "deb control archive must contain postinst")
            if packaged.exists():
                check(packaged.stat().st_mode & 0o111,
                      "packaged postinst must be executable")
                # BUG-117: the shipped script itself, not just the
                # generated copy in the build tree, must carry the
                # ordered upgrade commands.
                pkg_text = packaged.read_text()
                check(cmd_order(pkg_text),
                      "packaged postinst must daemon-reload before try-restart")
                check(pkg_text == postinst,
                      "packaged postinst must match generated postinst")
        listing = subprocess.run(["dpkg-deb", "-c", deb], capture_output=True,
                                 text=True)
        check(listing.returncode == 0,
              f"dpkg-deb -c must succeed (rc={listing.returncode})")
        for suffix in (
                "share/applications/steadipie.desktop",
                "share/icons/hicolor/scalable/apps/steadipie.svg",
                "/etc/logrotate.d/steadipie",
                "/etc/opt/chrome/native-messaging-hosts/steadipie_native_host.json",
                "/etc/chromium/native-messaging-hosts/steadipie_native_host.json",
                "mozilla/native-messaging-hosts/steadipie_native_host.json"):
            check(suffix in listing.stdout,
                  f"deb must install {suffix}")
        with tempfile.TemporaryDirectory() as td:
            ext = subprocess.run(["dpkg-deb", "-x", deb, td],
                                 capture_output=True, text=True)
            check(ext.returncode == 0,
                  f"dpkg-deb -x must succeed (rc={ext.returncode})")
            root = pathlib.Path(td)
            manifests = list(root.rglob("steadipie_native_host.json"))
            chrome = next((p for p in manifests
                           if "opt/chrome" in p.as_posix()), None)
            chromium = next((p for p in manifests
                             if "/etc/chromium/" in p.as_posix()), None)
            firefox = next((p for p in manifests
                            if "mozilla" in p.as_posix()), None)
            check(chrome is not None and chromium is not None and
                  firefox is not None,
                  "deb must contain Chrome, Chromium and Firefox native manifests")
            for label, path in (("Chrome", chrome), ("Chromium", chromium)):
                if path is not None and derived_chromium_id:
                    try:
                        data = json.loads(path.read_text())
                        expected = f"chrome-extension://{derived_chromium_id}/"
                        check(data.get("allowed_origins") == [expected],
                              f"packaged {label} native manifest origin mismatch")
                    except Exception as exc:  # noqa: BLE001
                        check(False, f"packaged {label} manifest invalid: {exc}")
            dlist = list(root.rglob("steadipie.desktop"))
            check(len(dlist) == 1 and dlist[0].read_text() == desktop_text,
                  "packaged desktop entry must match generated desktop entry")
            ilist = list(root.rglob("steadipie.svg"))
            check(len(ilist) == 1, "packaged icon missing")
            llist = list(root.rglob("logrotate.d/steadipie"))
            check(len(llist) == 1 and llist[0].read_text() == logrotate_text,
                  "packaged logrotate snippet must match generated snippet")
    elif not (build / "steadipie-daemon").exists():
        print("packaging: no built daemon (deb checks skipped)")

    if failures:
        print(f"packaging: {failures} check(s) failed")
        return 1
    print("packaging: all checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
