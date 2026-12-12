#!/bin/sh
# Sets up the far end of the veth pair and serves DNS + HTTPS. Runs in its own
# network namespace, started by killswitch.sh. The main side moves veth1 in
# after this starts, so wait for it before configuring the address.
set -u
W=$1
ip link set lo up
for _ in $(seq 1 50); do
    ip link show veth1 >/dev/null 2>&1 && break
    sleep 0.1
done
ip addr add 10.9.0.2/24 dev veth1 || exit 1
ip link set veth1 up
python3 "$W/dns_server.py" >/dev/null 2>&1 &
echo $! > "$W/dns.pid"
exec python3 "$W/https_server.py" "$W" >/dev/null 2>&1
