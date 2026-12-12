#!/usr/bin/env python3
"""Tiny DNS server for the integration test: answers every A query with
10.9.0.2, refuses nothing else. Runs inside the peer namespace only."""
import socket
import struct
import threading


def reply(data):
    tid = data[:2]
    q = data[12:]
    i = 0
    while q[i] != 0:
        i += 1 + q[i]
    qtype = struct.unpack('!H', q[i + 1:i + 3])[0]
    question = q[:i + 1 + 4]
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
        except (OSError, IndexError, struct.error):
            pass


def serve_tcp():
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(('0.0.0.0', 53))
    s.listen(8)
    while True:
        conn, _ = s.accept()
        try:
            head = conn.recv(2)
            length = struct.unpack('!H', head)[0]
            data = b''
            while len(data) < length:
                data += conn.recv(length - len(data))
            out = reply(data)
            conn.sendall(struct.pack('!H', len(out)) + out)
        except (OSError, IndexError, struct.error):
            pass
        finally:
            conn.close()


threading.Thread(target=serve_tcp, daemon=True).start()
serve_udp()
