#!/usr/bin/env python3
"""Smoke test for efserver: joins two clients, verifies WELCOME/DATA fan-out/
PROBE/HEARTBEAT, prints a PASS/FAIL summary.

Usage: python3 test_client.py [server_ip] [port]
"""
import socket
import struct
import sys
import time

MAGIC = 0x53524742
HDR = "<IIBBH"

T_HELLO, T_WELCOME, T_DATA, T_HEARTBEAT = 1, 2, 3, 4
T_KEEPALIVE, T_PROBE, T_PONG, T_DROPPED, T_BYE = 5, 6, 7, 8, 9


def build(token, t, aux, payload=b""):
    return struct.pack(HDR, MAGIC, token, t, aux, len(payload)) + payload


def parse(d):
    magic, token, t, aux, ln = struct.unpack(HDR, d[:12])
    assert magic == MAGIC, "bad magic"
    return token, t, aux, d[12:12 + ln]


def main():
    ip = sys.argv[1] if len(sys.argv) > 1 else "127.0.0.1"
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 4380
    results = {}

    def check(name, ok):
        results[name] = ok
        print(("PASS " if ok else "FAIL ") + name)

    socks = []
    slots = []
    tokens = []
    for i in range(2):
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.settimeout(0.2)
        s.sendto(build(0, T_HELLO, 0), (ip, port))
        got = None
        deadline = time.time() + 2
        while time.time() < deadline and got is None:
            try:
                d, _ = s.recvfrom(2048)
                _, t, aux, pl = parse(d)
                if t == T_WELCOME:
                    got = (aux, struct.unpack("<III", pl[:12]))
            except socket.timeout:
                pass
        check(f"client{i} WELCOME", got is not None and got[0] == i + 1)
        slots.append(got[0] if got else 0)
        tokens.append(got[1][0] if got else 0)
        socks.append(s)

    check("distinct slots", slots[0] != slots[1] and slots == [1, 2])

    # A sends a command frame; B must receive it with aux = A's slot
    payload = bytes([0x3E, 0x01, 0x00, 0x00, 0x64, 0x00, 0x00, 0x00]) + b"cmd123"
    socks[0].sendto(build(tokens[0], T_DATA, slots[0], payload), (ip, port))
    got = None
    deadline = time.time() + 2
    while time.time() < deadline and got is None:
        try:
            d, _ = socks[1].recvfrom(2048)
            _, t, aux, pl = parse(d)
            if t == T_DATA:
                got = (aux, pl)
        except socket.timeout:
            pass
    check("DATA fan-out (origin excluded, aux=originSlot)",
          got is not None and got[0] == slots[0] and got[1] == payload)

    # B must NOT receive its own DATA back
    socks[1].sendto(build(tokens[1], T_DATA, slots[1], payload), (ip, port))
    saw_own = False
    saw_other = False
    deadline = time.time() + 1.0
    while time.time() < deadline:
        try:
            d, _ = socks[0].recvfrom(2048)
            _, t, aux, pl = parse(d)
            if t == T_DATA and aux == slots[1]:
                saw_other = True
        except socket.timeout:
            break
    socks[1].settimeout(0.5)
    try:
        while True:
            d, _ = socks[1].recvfrom(2048)
            _, t, aux, pl = parse(d)
            if t == T_DATA and aux == slots[1]:
                saw_own = True
    except socket.timeout:
        pass
    check("origin does not receive own DATA", saw_other and not saw_own)

    # PROBE -> PONG; then expect HEARTBEAT with rtt set
    deadline = time.time() + 3
    probed = False
    hb_rtt = None
    while time.time() < deadline and (not probed or hb_rtt is None):
        for s in socks:
            s.sendto(build(tokens[0], T_KEEPALIVE, 0), (ip, port))
            try:
                d, _ = s.recvfrom(2048)
                _, t, aux, pl = parse(d)
                if t == T_PROBE:
                    ts = struct.unpack("<I", pl[:4])[0]
                    s.sendto(build(tokens[0], T_PONG, 0, struct.pack("<I", ts)), (ip, port))
                    probed = True
                elif t == T_HEARTBEAT:
                    rtt, grant = struct.unpack("<II", pl[:8])
                    if rtt > 0:
                        hb_rtt = (rtt, grant)
            except socket.timeout:
                pass
        time.sleep(0.05)
    check("PROBE/PONG -> HEARTBEAT carries rtt", probed and hb_rtt is not None and 0 < hb_rtt[0] < 60000)
    check("HEARTBEAT grant == 2", hb_rtt is not None and hb_rtt[1] == 2)

    ok = all(results.values())
    print("SUMMARY:", "PASS" if ok else "FAIL")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
