# Threat Model (stub)

This is a stub. It is expanded as the architecture is built and must be kept
honest (AGENTS.md §8).

## What this project is

A tool that keeps a user's network identity consistent with their current
public IP. It does not change the IP; it aligns everything around it.

## What it protects against

- Identity leaks when the connection changes or drops (kill switch, fail closed).
- DNS and IPv6 leaks outside the chosen tunnel.
- WebRTC, geolocation, timezone, locale, and browser fingerprint mismatches.
- Silent changes to protection state: every change is logged.

## What it does NOT protect against

- IP spoofing or hiding the IP from the network. Not a VPN and not an
  anonymity guarantee.
- Malware or privileged attackers on the host.
- Compromise of the user's own VPN or resolver.
- Advanced fingerprinting that detects script-level overrides.

## Trust boundaries

- The daemon is privileged and owns all state changes.
- The UI, CLI, and browser extension are untrusted clients; they may only
  request changes over IPC.
- All external input (IPC, config, extension messages, DNS, HTTP) is treated
  as hostile and validated.
- The optional offline geo file (MaxMind DB) is user-supplied external input:
  it is memory-mapped and read through libmaxminddb, and only fixed-size text
  and numeric fields are copied out.
- The firewall backend runs the system `nft` binary (found through `PATH`) and
  manages only its own dedicated table. Rulesets are replaced atomically; it
  never flushes or edits tables it did not create.

## Update policy

Update this file whenever the architecture changes.
