# Old-name leftovers: check and cleanup

Some earlier development builds used the temporary product name. Leftovers can
interfere with tests (a stale unit, firewall table, cgroup, DNS backup or data
directory). Run the **read-only check** first:

```
bash scripts/leftover_check.sh
```

It changes nothing. It lists old-name systemd units, nftables tables, cgroups,
directories under `/var/lib`, `/run`, `/var/log`, `/etc` and `/usr`, DNS
takeover backups, saved original-timezone records and old native-messaging
manifests. Some locations (nftables, `/var/lib`, cgroups) may require an
elevated shell to read; the check reports when it cannot read them. It exits 0
after a successful scan, whether or not anything was found.

---

## OWNER CLEANUP PROCEDURE (manual — not run automatically)

**Read this whole section before running any of it.** The agent does not run
these commands. Stop any old daemon/service first, keep a backup of anything
you are unsure about, and only delete things the check actually listed. Never
flush the whole nftables ruleset; delete only the old product's table.

### 1. Old package or binaries

Check whether an old package is installed and remove it through the package
manager if so:

```
dpkg -l | grep -i maskwright
```

If a package is listed, use `sudo apt remove <package-name>` instead of
deleting its files by hand. For manually installed old binaries, remove only the
paths the check listed (for example `/usr/local/bin/maskwright*`).

### 2. Old systemd unit

If the check listed a `maskwright.service` unit or drop-in:

```
sudo systemctl disable --now maskwright.service
sudo rm -f /etc/systemd/system/maskwright.service
sudo rm -rf /etc/systemd/system/maskwright.service.d
# remove any /etc/systemd/system/*.wants/maskwright.service symlink it listed
sudo systemctl daemon-reload
sudo systemctl reset-failed maskwright.service 2>/dev/null || true
```

If the check listed a unit under `/usr/lib/systemd/system` or
`/lib/systemd/system`, remove the old package instead of editing package-owned
files.

### 3. Old nftables table

If the check listed a table whose name is `maskwright`:

```
sudo nft list table inet maskwright
```

Confirm it is the old product's table (its rules mention the old binary/table
only), then delete just that table:

```
sudo nft delete table inet maskwright
```

Do **not** run `nft flush ruleset` — other firewall rules on the machine are
not ours. If the old table has a different family/name, use the exact line the
check printed.

### 4. Old cgroups

If `/sys/fs/cgroup/maskwright-run` exists, make sure no old launcher processes
are still in it:

```
cat /sys/fs/cgroup/maskwright-run/cgroup.procs
```

Stop those processes, then remove only the empty old-name directories:

```
sudo rmdir /sys/fs/cgroup/maskwright-run/* 2>/dev/null || true
sudo rmdir /sys/fs/cgroup/maskwright-run
```

If `rmdir` fails because a process is still inside, stop that process first;
do not delete cgroup files by hand.

### 5. Old DNS takeover / resolv.conf backup

If the check found `/etc/resolv.conf.maskwright-backup` or an old marker line
`# maskwright: DNS takeover active` in `/etc/resolv.conf`, restore the original
resolver state **before** deleting the backup. If the old `maskwrightctl`
binary is still available, `sudo maskwrightctl dns-restore` is the safe route.

Otherwise the backup is a binary `MWRB1` record written by the app. This
Python snippet restores the original state and then removes the backup; run it
only when you have verified the backup exists and you intend to restore it:

```
sudo python3 - <<'PY'
import os, pathlib, struct
path = pathlib.Path('/etc/resolv.conf')
backup = pathlib.Path('/etc/resolv.conf.maskwright-backup')
raw = backup.read_bytes()
if raw[:5] != b'MWRB1' or len(raw) < 24:
    raise SystemExit('not an MWRB1 backup; stop and inspect')
kind = raw[5]
mode, uid, gid, n = struct.unpack('<IIII', raw[8:24])
payload = raw[24:24 + n]
if kind == 0:          # original was missing
    path.unlink(missing_ok=True)
elif kind == 1:        # regular file
    with open(path, 'wb') as f:
        f.write(payload)
    os.chown(path, uid, gid)
    os.chmod(path, mode)
elif kind == 2:        # symlink
    tmp = path.with_name(path.name + '.restore.tmp')
    tmp.unlink(missing_ok=True)
    os.symlink(payload.decode(), tmp)
    os.replace(tmp, path)
else:
    raise SystemExit('unknown backup kind; stop and inspect')
backup.unlink()
print('restored /etc/resolv.conf')
PY
```

For an old NetworkManager drop-in (`/etc/NetworkManager/conf.d/90-maskwright-dns.conf`
or its `.maskwright-backup`), remove the old drop-in only after stopping the old
daemon; if a `.maskwright-backup` exists restore it first the same way (rename
it over the drop-in) before removing the marker file, then reload NetworkManager
with `sudo nmcli general reload` if it is running.

### 6. Old directories and saved timezone

The app stores its state under `/var/lib/maskwright` (settings, profiles,
rules, apps and encrypted history) and logs under `/var/log/maskwright`;
`/run/maskwright` is runtime state. If any exist:

1. Read `/var/lib/maskwright/settings.conf` first. If it contains
   `tz_original=<zone>` and the current system zone differs, restore the zone
   you want with `sudo timedatectl set-timezone <zone>` before deleting the
   old directory, so the saved original timezone is not lost.
2. Back up or inspect the directory, then remove only the old-name paths:

```
sudo rm -rf /var/lib/maskwright
sudo rm -rf /var/log/maskwright
sudo rm -rf /run/maskwright
sudo rm -rf /etc/maskwright
```

Do not remove `/var/lib/steadipie` or `/run/steadipie` unless you separately
intend to reset the current app's state.

### 7. Old browser manifests and extension files

Remove only the old-name files the check listed, for example:

```
rm -f ~/.mozilla/native-messaging-hosts/maskwright_native_host.json
rm -f ~/.config/chromium/NativeMessagingHosts/maskwright_native_host.json
rm -f ~/.config/google-chrome/NativeMessagingHosts/maskwright_native_host.json
```

System-wide old manifests (under `/usr/lib/mozilla/native-messaging-hosts/`,
`/etc/opt/chrome/native-messaging-hosts/` or `/usr/lib/chromium/`) and
`/usr/share/maskwright` are package-owned if the old package was installed;
remove them with the package manager. Remove an old unpacked extension from the
browser's extensions page if it is still loaded.

### 8. Verify

Run the read-only check again until it reports no old-name artifacts:

```
bash scripts/leftover_check.sh
```

After cleanup, confirm DNS still resolves and (if you changed firewall or
timezone state) that `nft list ruleset`, `/etc/resolv.conf` and
`timedatectl status` show what you expect. Recovery of the current product is
documented in `docs/RECOVERY.md`.
