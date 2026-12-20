#!/usr/bin/env python3
"""Smoke test for efserver: joins two clients, verifies WELCOME/DATA fan-out/
PROBE/HEARTBEAT, prints a PASS/FAIL summary.

Usage:
  python3 test_client.py [server_ip] [port]            # basic 2-client room
  python3 test_client.py [server_ip] [port] rooms      # two concurrent lobbies
"""
import socket
import struct
import sys
import time

MAGIC = 0x53524742
HDR = "<IIBBH"

T_HELLO, T_WELCOME, T_DATA, T_HEARTBEAT = 1, 2, 3, 4
T_KEEPALIVE, T_PROBE, T_PONG, T_DROPPED, T_BYE = 5, 6, 7, 8, 9


def room_key(name):
    """16-byte lobby key (server treats all-zero as the legacy default room)."""
    k = name.encode()[:16]
    return k + bytes(16 - len(k))


def build(token, t, aux, payload=b""):
    return struct.pack(HDR, MAGIC, token, t, aux, len(payload)) + payload


def parse(d):
    magic, token, t, aux, ln = struct.unpack(HDR, d[:12])
    assert magic == MAGIC, "bad magic"
    return token, t, aux, d[12:12 + ln]


def hello(ip, port, key):
    """Send HELLO with a room key; return (sock, slot, token) or (sock, None, None)."""
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.settimeout(0.2)
    s.sendto(build(0, T_HELLO, 0, key), (ip, port))
    deadline = time.time() + 2
    while time.time() < deadline:
        try:
            d, _ = s.recvfrom(2048)
            _, t, aux, pl = parse(d)
            if t == T_WELCOME:
                return s, aux, struct.unpack("<III", pl[:12])[0]
        except socket.timeout:
            pass
    return s, None, None


def recv_welcome_and_data(s, want_data_from_slot=None, timeout=2.0):
    """Collect datagrams; return (welcome, data_from_slot_seen, any_data)."""
    welcome = None
    got = False
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            d, _ = s.recvfrom(2048)
            _, t, aux, pl = parse(d)
            if t == T_WELCOME and welcome is None:
                welcome = (aux, struct.unpack("<III", pl[:12]))
            elif t == T_DATA:
                got = True
                if want_data_from_slot is not None and aux == want_data_from_slot:
                    return welcome, True, True
        except socket.timeout:
            pass
    return welcome, got, got


def main():
    ip = sys.argv[1] if len(sys.argv) > 1 else "127.0.0.1"
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 4380
    mode = sys.argv[3] if len(sys.argv) > 3 else "basic"
    if mode == "rooms":
        sys.exit(run_rooms_test(ip, port))
    results = {}

    def check(name, ok):
        results[name] = ok
        print(("PASS " if ok else "FAIL ") + name)

    socks = []
    slots = []
    tokens = []
    for i in range(2):
        s, slot, tok = hello(ip, port, bytes(16))
        check(f"client{i} WELCOME", slot != 0)
        slots.append(slot if slot else 0)
        tokens.append(tok if tok else 0)
        socks.append(s)

    check("distinct slots", slots[0] != slots[1] and slots[0] and slots[1])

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

    for s, tok, sl in zip(socks, tokens, slots):       # leave cleanly
        if tok:
            s.sendto(build(tok, T_BYE, sl), (ip, port))

    ok = all(results.values())
    print("SUMMARY:", "PASS" if ok else "FAIL")
    sys.exit(0 if ok else 1)


def run_rooms_test(ip, port):
    """Two concurrent lobbies must be fully isolated; BYE must free the slot."""
    results = {}

    def check(name, ok):
        results[name] = ok
        print(("PASS " if ok else "FAIL ") + name)

    ka, kb = room_key("LOBBY-A"), room_key("LOBBY-B")
    a1, a1slot, a1tok = hello(ip, port, ka)
    a2, a2slot, a2tok = hello(ip, port, ka)
    b1, b1slot, b1tok = hello(ip, port, kb)
    b2, b2slot, b2tok = hello(ip, port, kb)
    check("room A slots 1,2", a1slot == 1 and a2slot == 2)
    check("room B slots 1,2 (independent)", b1slot == 1 and b2slot == 2)

    payload = bytes([0x3E, 0x01, 0x00, 0x00, 0x64, 0x00, 0x00, 0x00]) + b"cmd123"
    a1.sendto(build(a1tok, T_DATA, a1slot, payload), (ip, port))
    _, a2_got, a2_any = recv_welcome_and_data(a2, want_data_from_slot=a1slot)
    check("DATA crosses within room A", a2_got and a2_any)
    _, b1_leak, b1_any = recv_welcome_and_data(b1, timeout=1.0)
    _, b2_leak, b2_any = recv_welcome_and_data(b2, timeout=1.0)
    check("no DATA leak into room B", not b1_leak and not b2_leak and not b1_any and not b2_any)

    # BYE frees the slot immediately for the next joiner in that room
    a2.sendto(build(a2tok, T_BYE, a2slot), (ip, port))
    time.sleep(0.3)
    a3, a3slot, a3tok = hello(ip, port, ka)
    check("BYE frees room A slot for rejoin", a3slot == 2)

    for s in (a1, a3, b1, b2):
        s.close()
    ok = all(results.values())
    print("SUMMARY:", "PASS" if ok else "FAIL")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
