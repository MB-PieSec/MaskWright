#!/usr/bin/env python3
"""Tiny DNS server for the integration test: answers every A query with
10.9.0.2, refuses nothing else. Runs inside the peer namespace only."""
import socket
import struct
import sys
import threading


def reply(data):
    if len(data) < 12:
        raise ValueError("short DNS query")
    tid = data[:2]
    q = data[12:]
    i = 0
    while i < len(q) and q[i] != 0:
        if i + 1 + q[i] > len(q):
            raise ValueError("truncated DNS name")
        i += 1 + q[i]
    if i + 5 > len(q):
        raise ValueError("missing question")
    qtype = struct.unpack('!H', q[i + 1:i + 3])[0]
    question = q[:i + 5]
    ans = b''
    if qtype == 1:  # A only; AAAA gets an empty NOERROR reply
        ans = (b'\xc0\x0c' + struct.pack('!HHIH', 1, 1, 60, 4) +
               socket.inet_aton('10.9.0.2'))
    return (tid + struct.pack('!HHHHH', 0x8180, 1, 1 if ans else 0, 0, 0) +
            question + ans)


def serve_udp():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(('0.0.0.0', 53))
    while True:
        data, addr = s.recvfrom(1500)
        try:
            s.sendto(reply(data), addr)
        except (OSError, ValueError, IndexError, struct.error) as err:
            print(f"dns_server: malformed UDP packet: {err}", file=sys.stderr)


def recv_exact(conn, n):
    out = b''
    while len(out) < n:
        chunk = conn.recv(n - len(out))
        if not chunk:
            return None
        out += chunk
    return out


def serve_tcp():
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(('0.0.0.0', 53))
    s.listen(8)
    while True:
        conn, _ = s.accept()
        try:
            conn.settimeout(5)
            head = recv_exact(conn, 2)
            if head is None:
                continue
            length = struct.unpack('!H', head)[0]
            if length < 12 or length > 512:
                print(f"dns_server: malformed TCP length {length}",
                      file=sys.stderr)
                continue
            data = recv_exact(conn, length)
            if data is None:
                continue
            out = reply(data)
            conn.sendall(struct.pack('!H', len(out)) + out)
        except (OSError, ValueError, IndexError, struct.error) as err:
            print(f"dns_server: TCP error: {err}", file=sys.stderr)
        finally:
            conn.close()


threading.Thread(target=serve_tcp, daemon=True).start()
serve_udp()
