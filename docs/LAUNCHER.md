# Per-app launcher (Tier 2, M9.1)

```
maskwright-run [--socket PATH] <profile> -- <command> [args...]
```

`maskwright-run` starts one command under a named profile. It asks the daemon
for the profile list (the daemon is the authority), then:

- **Timezone:** sets `TZ` from the profile — its custom IANA id, or the
  geo-derived timezone for `follow-ip`. `system` unsets `TZ`, so the command
  truly inherits the machine zone even if your shell exported one. An
  unusable id (not under `/usr/share/zoneinfo`, or no geo timezone known yet)
  warns and inherits instead of failing.
- **Locale:** when the profile has a locale, sets `LANG` and `LC_ALL` to it.
- **Cgroup:** creates `/sys/fs/cgroup/maskwright-run/maskwright-<pid>/`
  (cgroup v2) and puts the child in it before exec, then removes the group
  when the command exits. This is best effort: on a typical desktop the
  management tree is root-owned, creation fails, and the launcher warns and
  runs anyway with only the environment applied. Grouping only becomes a
  protection boundary when per-app firewall rules can match it (M9.2, which
  needs a delegated subtree owned by the daemon).

The exit status is the command's (128+signal when killed). The command is run
with `execvp` and an argument array — never through a shell — so arguments
can contain spaces and metacharacters safely.

Honest limits: Tier 2 applies **only** to commands launched this way. Apps
started any other way get Tier 1 (network) protection only. `TZ`/`LANG` are
honoured by most, not all, programs. The Apps screen that drives this is
M9.4.
