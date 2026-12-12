#!/usr/bin/env python3
"""Waits for the daemon's systemd readiness datagram, then records what the
firewall looked like at that moment. Usage: notify_probe.py SOCKET WORK TABLE"""
import os
import socket
import subprocess
import sys

sock_path, work, table = sys.argv[1], sys.argv[2], sys.argv[3]

s = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
s.bind(sock_path)
data = s.recv(64)
with open(os.path.join(work, 'ready.txt'), 'wb') as f:
    f.write(data)

# READY must not arrive before the blocking ruleset exists.
r = subprocess.run(['nft', 'list', 'table', 'inet', table],
                   capture_output=True, text=True)
with open(os.path.join(work, 'ready_nft.txt'), 'w') as f:
    f.write(r.stdout + r.stderr)
