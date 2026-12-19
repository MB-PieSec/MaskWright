#!/usr/bin/env bash
# Self-check for the namespace lab. Runs inside the client namespace.
set -u

PASS=0
FAIL=0
SKIP=0

chk() {
    if eval "$2"; then
        echo "PASS: $1"
        PASS=$((PASS + 1))
    else
        echo "FAIL: $1"
        FAIL=$((FAIL + 1))
    fi
}

get_ip() {
    curl -fsS --max-time 2 --cacert "$MW_LAB_CA" "$MW_LAB_ENDPOINT" \
        2>/dev/null | tr -d '\r\n'
}
wait_ip() { # wanted ip
    local i
    for ((i = 0; i < 60; i++)); do
        [ "$(get_ip)" = "$1" ] && return 0
        sleep 0.2
    done
    return 1
}
dns_ok() {
    python3 "$MW_LAB_DIR/lab_dns_check.py" "$1" >/dev/null 2>&1
}
wait_dns() {
    local i
    for ((i = 0; i < 30; i++)); do
        dns_ok plain && return 0
        sleep 0.1
    done
    return 1
}
http_ok() {
    curl -fsS --max-time 2 --cacert "$MW_LAB_CA" "$MW_LAB_ENDPOINT" \
        >/dev/null 2>&1
}
wait_http_down() {
    local i
    for ((i = 0; i < 50; i++)); do
        http_ok || return 0
        sleep 0.1
    done
    return 1
}
wait_plain_dns_down() {
    local i
    for ((i = 0; i < 50; i++)); do
        dns_ok plain || return 0
        sleep 0.1
    done
    return 1
}
wait_direct_http() {
    local i
    for ((i = 0; i < 50; i++)); do
        if [ "$(curl -fsS --max-time 2 http://check.test/ 2>/dev/null | tr -d '\r\n')" = "$1" ]; then
            return 0
        fi
        sleep 0.1
    done
    return 1
}

chk "tunnel up exits through 10.20.0.3" "wait_ip 10.20.0.3"
labctl answer 203.0.113.77
chk "the IP-check answer is controlled by the test" "wait_ip 203.0.113.77"
labctl answer clear
chk "clearing the answer restores the observed exit" "wait_ip 10.20.0.3"

labctl tunnel up 10.20.0.4
chk "tunnel up with a different exit IP" "wait_ip 10.20.0.4"
labctl tunnel down
chk "tunnel down falls back to the physical exit 10.20.0.2" "wait_ip 10.20.0.2"
labctl tunnel up
chk "tunnel back up uses the configured exit" "wait_ip 10.20.0.4"

labctl link flap 0.3
chk "link flap recovers the tunnel" "wait_ip 10.20.0.4"
labctl link down
chk "link down cuts the path" "wait_http_down"
labctl link up
chk "link up restores the path" "wait_ip 10.20.0.4"

chk "plain DNS answers" "dns_ok plain"
chk "DoT answers" "dns_ok dot"
chk "DoH answers" "dns_ok doh"
labctl dns down
chk "DNS dying stops plain DNS" "wait_plain_dns_down"
labctl dns up
chk "DNS up restores plain DNS" "wait_dns"

labctl loss 100
chk "100% loss cuts the path" "wait_http_down"
labctl loss 0
chk "clearing loss restores the path" "wait_ip 10.20.0.4"

labctl captive on
chk "captive portal redirects HTTP" \
    "[ \"\$(curl -sS --max-time 2 -o /dev/null -w '%{http_code} %{redirect_url}' http://check.test/ 2>/dev/null)\" = '302 http://portal.lab/login' ]"
labctl captive off
chk "captive off restores direct HTTP" "wait_direct_http 10.20.0.4"

echo "RESULT pass=$PASS fail=$FAIL skip=$SKIP"
echo "SUMMARY lab_selfcheck: run=$((PASS + FAIL)) passed=$PASS failed=$FAIL skipped=$SKIP"
echo "summary (lab selfcheck): $PASS passed, $FAIL failed"
if [ "$FAIL" -ne 0 ]; then
    exit 1
fi
if [ "$SKIP" -gt 0 ] && [ "${MW_STRICT_SKIPS:-0}" = "1" ]; then
    echo "FAIL: strict mode rejects skipped scenarios" >&2
    exit 1
fi
exit 0
