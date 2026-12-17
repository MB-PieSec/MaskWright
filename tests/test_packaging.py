#!/usr/bin/env python3
"""Packaging generation checks (Batch B): the generated systemd unit, the
CPack DEB metadata and the maintainer script must match what the daemon
and the install actually need.

Usage: test_packaging.py <build-dir>
Exits nonzero with FAIL lines when a check does not hold.
"""
import pathlib
import sys

failures = 0


def check(cond, label):
    global failures
    if not cond:
        failures += 1
        print(f"FAIL: {label}")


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
    check("--kill-switch $MW_DAEMON_ARGS" in unit,
          "unit ExecStart must retain unbraced $MW_DAEMON_ARGS")
    check("--kill-switch ${" not in unit,
          "unit ExecStart must not contain braced ${MW_DAEMON_ARGS}")
    check("ExecStart=" in unit and "--kill-switch \n" not in unit
          and not unit.rstrip().endswith("--kill-switch"),
          "unit ExecStart must not end at bare --kill-switch")

    # BUG-074: the daemon must be able to write its state directory and
    # the /etc files DNS takeover edits under the sandbox.
    check("StateDirectory=" in unit,
          "unit must declare StateDirectory= for /var/lib/<slug>")
    check("ProtectSystem=full" in unit or "ReadWritePaths=" in unit,
          "unit must allow the /etc writes DNS takeover needs "
          "(ProtectSystem=full or ReadWritePaths=)")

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
    check("try-restart" in postinst,
          "postinst must try-restart an already-running service")
    check("systemctl enable" not in postinst
          and "systemctl start" not in postinst,
          "postinst must not enable/start the service on install")
    if postinst_path.exists():
        mode = postinst_path.stat().st_mode
        check(mode & 0o111, "generated postinst must be executable")

    if failures:
        print(f"packaging: {failures} check(s) failed")
        return 1
    print("packaging: all checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
