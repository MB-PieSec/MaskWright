# Recovery guide

Everything the app changes can be undone locally, without the app running.
Binary names below use the current product slug (`maskwright`); substitute
the final name after the rename (M13.3) — `systemctl`, file paths and
commands follow the slug.

## 1. No internet after the kill switch fired (Linux)

This is the fail-closed design working as intended: traffic stays blocked
until you act. In a root shell:

```
maskwrightctl disarm
```

`disarm` removes only this product's nftables table (`inet maskwright`).
If the CLI binary is unavailable, the equivalent manual step is:

```
nft delete table inet maskwright
```

(Delete **only** that table — never flush ruleset-wide; other tables are
not ours.)

If the systemd unit keeps restarting the daemon and re-arming:

```
systemctl stop maskwright.service
maskwrightctl disarm
systemctl disable maskwright.service   # until your config is fixed
```

The daemon refuses `--kill-switch` without `--expect-ip`; check
`/etc/maskwright/daemon.conf` (`MW_DAEMON_ARGS`) for a stale expected IP,
pinned endpoint or endpoint URL, fix it, then re-enable. Full logs:
`journalctl -u maskwright.service` and `/var/log/maskwright/events.log`.

## 2. DNS stopped working after DNS takeover

```
maskwrightctl dns-restore
```

This restores the saved `/etc/resolv.conf` (backup kept next to it as
`/etc/resolv.conf.maskwright-backup`). As a temporary last resort you can
point `/etc/resolv.conf` at a resolver of your choice by hand — it is a
plain text file whose first `nameserver` line wins — but prefer
`dns-restore` so the daemon's saved state stays consistent.

## 3. Wrong timezone reported

The app only changes the reported zone, never the clock or NTP. Restore
the original zone from the window's Timezone screen (“Restore original”),
or with the OS tool — the original zone is shown in the UI and in
`timedatectl` history is *not* kept, so copy it from the window first:

```
timedatectl set-timezone <original-zone-from-the-UI>
```

## 4. Browser extension cannot reach the daemon

1. Is the daemon running (`maskwrightctl status`, needs the user socket)?
2. Does the native host exist where the manifest points? Compare
   `/usr/lib/mozilla/native-messaging-hosts/maskwright_native_host.json`
   (Firefox) or `/etc/opt/chrome/native-messaging-hosts/maskwright_native_host.json`
   (Chromium) — its `path` must be the installed `maskwright-native-host`.
3. Load the extension unpacked from
   `/usr/share/maskwright/extension/{firefox,chromium}` (or
   `extension/{firefox,chromium}` in a build tree) and reload the page.
4. A user-level manifest in `~/.mozilla/native-messaging-hosts/` or
   `~/.config/google-chrome/NativeMessagingHosts/` overrides the system
   one — check for a stale copy there.

## 5. Windows

From an **elevated** prompt:

```
maskwright-win-fw.exe disarm                          # remove WFP rules
maskwright-win-svc.exe stop                           # stop the service
maskwright-win-svc.exe uninstall                      # remove the service
```

`disarm` removes the persistent WFP filters (kill switch or app rules).
If the machine is offline, `disarm` is the recovery path — it needs no
service running.

## 6. Wipe everything (Linux install)

```
systemctl disable --now maskwright.service
maskwrightctl disarm
maskwrightctl dns-restore
rm -rf /var/lib/maskwright /var/log/maskwright /etc/maskwright /run/maskwright
```

Then remove the package (`dpkg -r maskwright`) or the files your install
prefix holds. The encrypted site history lives under the state directory
above; deleting it is irreversible — use the UI's export first if you need
it.
