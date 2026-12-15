# Per-app launcher (Tier 2, M9.1)

```
maskwright-run [--socket PATH] [--cgroup-root PATH] [--netns] <profile> -- <command> [args...]
```

`maskwright-run` starts one command under a named profile. It asks the daemon
for the profile list (the daemon is the authority), then:

- **Timezone:** sets `TZ` from the profile — its custom IANA id, or the
  geo-derived timezone for `follow-ip`. `system` unsets `TZ`, so the command
  truly inherits the machine zone even if your shell exported one. An
  unusable id (not under `/usr/share/zoneinfo`, or no geo timezone known yet)
  warns and inherits instead of failing.
- **Locale:** when the profile has a locale, sets `LANG` and `LC_ALL` to it.
- **Cgroup:** before launching, the launcher asks the daemon (`launch-prep`)
  to prepare `/sys/fs/cgroup/maskwright-run/<profile>/` and hand it to the
  calling user (M9.2), then puts the child in it. Per-app firewall rules
  (`cgroup|maskwright-run/<profile>|block|`) match that group with nftables'
  `socket cgroupv2` expression. If preparation or joining fails, the launcher
  warns and runs with only the environment: grouping is best effort because
  the cgroup tree is normally root-owned and delegation has to be arranged by
  the (root) daemon. A profile whose name contains `/` cannot be a group and
  always launches environment-only.

The exit status is the command's (128+signal when killed). The command is run
with `execvp` and an argument array — never through a shell — so arguments
can contain spaces and metacharacters safely.

## Network namespace mode (M9.3)

`--netns` puts the child in a private user+network namespace (created
unprivileged; the child maps only its own uid/gid inside) with loopback up
and no other interface: the command can reach nothing on any network. That
is deliberate isolation, not connectivity — apps that need the network must
not use it. If the namespace cannot be created the launcher exits 125
instead of launching connected. Named namespaces owned by root are out of
scope.

Honest limits: Tier 2 applies **only** to commands launched this way. Apps
started any other way get Tier 1 (network) protection only. `TZ`/`LANG` are
honoured by most, not all, programs. The Apps screen that drives this is
M9.4.
