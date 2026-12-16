#!/usr/bin/env python3
"""Queries the lab DNS server over plain UDP, DoT or DoH; exits 0 on the
expected A answer (10.20.0.1)."""
import os
import socket
import ssl
import struct
import sys
import urllib.request

CA = os.environ['MW_LAB_CA']
ANSWER = socket.inet_aton('10.20.0.1')
NAME = b'\x05check\x04test\x00'


def query():
    return (struct.pack('!HHHHHH', 0x1234, 0x0100, 1, 0, 0, 0) + NAME +
            struct.pack('!HH', 1, 1))


def ok(answer):
    return len(answer) >= 12 and answer[-4:] == ANSWER


def read_exact(sock, size):
    out = b''
    while len(out) < size:
        chunk = sock.recv(size - len(out))
        if not chunk:
            break
        out += chunk
    return out


def main(mode):
    q = query()
    if mode == 'plain':
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.settimeout(1.5)
        s.sendto(q, ('10.20.0.1', 53))
        return ok(s.recvfrom(512)[0])
    if mode == 'dot':
        ctx = ssl.create_default_context(cafile=CA)
        with socket.create_connection(('10.20.0.1', 853), timeout=2) as raw:
            with ctx.wrap_socket(raw, server_hostname='check.test') as tls:
                tls.sendall(struct.pack('!H', len(q)) + q)
                head = read_exact(tls, 2)
                if len(head) != 2:
                    return False
                return ok(read_exact(tls, struct.unpack('!H', head)[0]))
    if mode == 'doh':
        ctx = ssl.create_default_context(cafile=CA)
        req = urllib.request.Request(
            'https://check.test:8443/dns-query', data=q,
            headers={'Content-Type': 'application/dns-message'})
        with urllib.request.urlopen(req, timeout=3, context=ctx) as reply:
            return ok(reply.read())
    return False


try:
    sys.exit(0 if main(sys.argv[1]) else 1)
except Exception:
    sys.exit(1)
