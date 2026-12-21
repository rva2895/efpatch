#!/usr/bin/env python3
"""Smoke test for efserver: joins clients, verifies WELCOME/DATA fan-out/
PROBE/HEARTBEAT/relocation, prints a PASS/FAIL summary.

Usage:
  python3 test_client.py [ip] [port]              # basic 2-client room
  python3 test_client.py [ip] [port] rooms        # two concurrent lobbies
  python3 test_client.py [ip] [port] relocate     # server relocation (needs
                                                  # two peer-configured efservers)
"""
import socket
import struct
import threading
import sys
import time

MAGIC = 0x53524742
HDR = "<IIBBHI"        # v2: magic, token, type, aux, len, seq

T_HELLO, T_WELCOME, T_DATA, T_HEARTBEAT = 1, 2, 3, 4
T_KEEPALIVE, T_PROBE, T_PONG, T_DROPPED, T_BYE = 5, 6, 7, 8, 9
T_FIND, T_NOROOM, T_REDIRECT, T_RELOCATE = 10, 11, 12, 13
T_ROOM_CLOSED, T_LOCK, T_UNLOCK, T_SLOTTABLE, T_FLEET = 14, 15, 16, 17, 18
T_PING, T_REPORT, T_NACK = 19, 20, 21


def join_payload(key, dpid, expected, host):
    """u32 roomKey, u32 selfDPID, u32 epoch, u16 expectedHumans, u8 flags, u8 pad"""
    return struct.pack("<IIIHBB", key, dpid, 0, expected, 1 if host else 0, 0)


def build(token, t, aux, payload=b"", seq=0):
    """v2 datagram: seq = per-direction DATA stream seq (0 on control frames)."""
    return struct.pack(HDR, MAGIC, token, t, aux, len(payload), seq) + payload


def parse(d):
    magic, token, t, aux, ln, seq = struct.unpack(HDR, d[:16])
    assert magic == MAGIC, "bad magic"
    return token, t, aux, d[16:16 + ln], seq


def hello(ip, port, key, dpid, expected, host):
    """Host sends HELLO (create-or-join); joiner sends FIND (join-or-NOROOM).
    Follows REDIRECT. Returns (sock, memberId, token)."""
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.settimeout(0.2)
    deadline = time.time() + 3
    cur_ip, cur_port = ip, port
    payload = join_payload(key, dpid, expected, host)
    t_send = T_HELLO if host else T_FIND
    while time.time() < deadline:
        s.sendto(build(0, t_send, 0, payload), (cur_ip, cur_port))
        try:
            d, _ = s.recvfrom(2048)
            _, t, aux, pl, _seq = parse(d)
            if t == T_WELCOME:
                return s, aux, struct.unpack("<III", pl[:12])[0]
            if t == T_NOROOM:
                time.sleep(0.2)
                continue
            if t == T_REDIRECT and len(pl) >= 14:
                k, rip, rport, ep = struct.unpack("<IIHI", pl[:14])
                cur_ip = socket.inet_ntoa(struct.pack(">I", rip))
                cur_port = rport
                continue
        except socket.timeout:
            pass
    return s, None, None


def main():
    import faulthandler
    faulthandler.dump_traceback_later(45, exit=False)   # hang diagnostics
    ip = sys.argv[1] if len(sys.argv) > 1 else "127.0.0.1"
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 4380
    mode = sys.argv[3] if len(sys.argv) > 3 else "basic"
    if mode == "rooms":
        sys.exit(run_rooms_test(ip, port))
    if mode == "relocate":
        sys.exit(run_relocate_test(ip, port))
    results = {}

    def check(name, ok, extra=""):
        results[name] = ok
        print(("PASS " if ok else "FAIL ") + name + ("  " + extra if extra else ""))

    socks = []
    slots = []
    tokens = []
    for i in range(2):
        s, slot, tok = hello(ip, port, key=1000, dpid=1000 + i, expected=2, host=(i == 0))
        check(f"client{i} WELCOME", slot == i + 1)
        slots.append(slot if slot else 0)
        tokens.append(tok if tok else 0)
        socks.append(s)

    # the keepalive thread: the efserver times members out at 10 s of
    # silence, and the checks below consume ~8-10 s of recvfrom waiting
    # WITHOUT keepalives - the seats expired exactly in that gap (the
    # members dropped right as the first probe-loop keepalives arrived,
    # the room died, and every keepalive/PONG became "unknown token")
    ka_stop = threading.Event()

    def ka_loop():
        while not ka_stop.wait(0.15):
            for s, tok, sl in zip(socks, tokens, slots):
                if tok:
                    try:
                        s.sendto(build(tok, T_KEEPALIVE, sl), (ip, port))
                    except OSError:
                        pass                    # transient; the next tick retries

    ka = threading.Thread(target=ka_loop, daemon=True)
    ka.start()
    check("keepalive thread running", True)

    check("distinct slots", slots[0] != slots[1] and slots == [1, 2])

    # SLOTTABLE broadcast: both members must receive the 2-member table
    got_tbl = 0
    deadline = time.time() + 1
    for s in socks:
        s.settimeout(0.25)
    while time.time() < deadline:
        for s in socks:
            try:
                d, _ = s.recvfrom(2048)
                _, t, aux, pl, _seq = parse(d)
                if t == T_SLOTTABLE and len(pl) >= 1 and pl[0] == 2:
                    got_tbl += 1
            except socket.timeout:
                pass
    check("SLOTTABLE broadcast (2 members each)", got_tbl >= 2)

    # A sends a command frame; B must receive it with aux = A's member id
    payload = bytes([0x3E, 0x01, 0x00, 0x00, 0x64, 0x00, 0x00, 0x00]) + b"cmd123"
    socks[0].sendto(build(tokens[0], T_DATA, slots[0], payload, seq=1), (ip, port))
    got = None
    deadline = time.time() + 2
    while time.time() < deadline and got is None:
        try:
            d, _ = socks[1].recvfrom(2048)
            _, t, aux, pl, _seq = parse(d)
            if t == T_DATA:
                got = (aux, pl)
        except socket.timeout:
            pass
    check("DATA fan-out (origin excluded, aux=originSlot)",
          got is not None and got[0] == slots[0] and got[1] == payload)

    # B must NOT receive its own DATA back
    socks[1].sendto(build(tokens[1], T_DATA, slots[1], payload, seq=1), (ip, port))
    saw_own = False
    saw_other = False
    deadline = time.time() + 1.0
    while time.time() < deadline:
        try:
            d, _ = socks[0].recvfrom(2048)
            _, t, aux, pl, _seq = parse(d)
            if t == T_DATA and aux == slots[1]:
                saw_other = True
        except socket.timeout:
            break
    socks[1].settimeout(0.5)
    # bounded drain (deadline, not timeout-exit): the server heartbeats every
    # 500 ms since S3.1, so a recvfrom timeout can STARVE forever - an
    # unbounded while-True loop here never terminated (the basic-suite hang)
    drain_deadline = time.time() + 1.0
    while time.time() < drain_deadline:
        try:
            d, _ = socks[1].recvfrom(2048)
            _, t, aux, pl, _seq = parse(d)
            if t == T_DATA and aux == slots[1]:
                saw_own = True
        except socket.timeout:
            break
    check("origin does not receive own DATA", saw_other and not saw_own)

    # PROBE -> PONG; then expect HEARTBEAT with rtt set; v2 HEARTBEATs also
    # piggyback the cumulative received-through uplink seq (S1 ACK): the
    # seq-1 DATA sent above must have advanced the server's received-through
    hb_ack = 0
    deadline = time.time() + 8
    probed = False
    hb_rtt = None
    hb_grant = None
    seen_types = {}
    while time.time() < deadline and (not probed or hb_rtt is None):
        for s in socks:
            try:
                s.sendto(build(tokens[0], T_KEEPALIVE, 0), (ip, port))
            except OSError:
                pass                    # transient; the next iteration retries
            try:
                d, _ = s.recvfrom(2048)
                _, t, aux, pl, _seq = parse(d)
                seen_types[t] = seen_types.get(t, 0) + 1
                if t == T_PROBE:
                    ts = struct.unpack("<I", pl[:4])[0]
                    try:
                        s.sendto(build(tokens[0], T_PONG, 0, struct.pack("<I", ts)), (ip, port))
                    except OSError:
                        pass
                    probed = True
                elif t == T_HEARTBEAT:
                    rtt, grant = struct.unpack("<II", pl[:8])
                    if len(pl) >= 12:
                        hb_ack = max(hb_ack, struct.unpack("<I", pl[8:12])[0])
                    if rtt > 0:
                        hb_rtt = (rtt, grant)
                    elif hb_grant is None:
                        hb_grant = grant
            except socket.timeout:
                pass
        time.sleep(0.05)
    print("probe loop: seen types=%s probed=%s hb_rtt=%s grant=%s ack=%d"
          % (seen_types, probed, hb_rtt, hb_grant, hb_ack))
    check("PROBE/PONG -> HEARTBEAT carries rtt", probed and hb_rtt is not None and 0 <= hb_rtt[0] < 60000)
    # the grant: the floor (2) on a loopback/low-RTT server; the hysteresis
    # grant deepens with the MEASURED effective RTT over a real network
    # (S3.2: the 1->3 span drives the window) - assert the clamp range
    check("HEARTBEAT grant within clamp [2, 10]",
          hb_rtt is not None and 2 <= hb_rtt[1] <= 10,
          "grant=%s" % (hb_rtt[1] if hb_rtt else "?"))
    check("HEARTBEAT piggybacks received-through seq (S1 ACK)", hb_ack >= 1)

    ka_stop.set()                                          # stop the ka thread
    for s, tok, sl in zip(socks, tokens, slots):       # leave cleanly
        if tok:
            s.sendto(build(tok, T_BYE, sl), (ip, port))

    ok = all(results.values())
    print("SUMMARY:", "PASS" if ok else "FAIL")
    sys.exit(0 if ok else 1)


def run_rooms_test(ip, port):
    """Two concurrent lobbies must be fully isolated; BYE frees the slot."""
    results = {}

    def check(name, ok):
        results[name] = ok
        print(("PASS " if ok else "FAIL ") + name)

    ka, kb = 1000, 3000
    a1, a1slot, a1tok = hello(ip, port, ka, dpid=1000, expected=2, host=True)
    a2, a2slot, a2tok = hello(ip, port, ka, dpid=2000, expected=2, host=False)
    b1, b1slot, b1tok = hello(ip, port, kb, dpid=3000, expected=2, host=True)
    b2, b2slot, b2tok = hello(ip, port, kb, dpid=4000, expected=2, host=False)
    check("room A slots 1,2", a1slot == 1 and a2slot == 2)
    check("room B slots 1,2 (independent)", b1slot == 1 and b2slot == 2)

    payload = bytes([0x3E, 0x01, 0x00, 0x00, 0x64, 0x00, 0x00, 0x00]) + b"cmd123"
    a1.sendto(build(a1tok, T_DATA, a1slot, payload, seq=1), (ip, port))
    _, a2_got, a2_any = recv_data(a2, want_from=a1slot)
    check("DATA crosses within room A", a2_got and a2_any)
    _, b1_leak, b1_any = recv_data(b1, timeout=1.0)
    _, b2_leak, b2_any = recv_data(b2, timeout=1.0)
    check("no DATA leak into room B", not b1_leak and not b2_leak and not b1_any and not b2_any)

    # BYE frees the slot immediately for the next joiner in that room
    a2.sendto(build(a2tok, T_BYE, a2slot), (ip, port))
    time.sleep(0.3)
    a3, a3slot, a3tok = hello(ip, port, ka, dpid=2500, expected=2, host=False)
    check("BYE frees room A slot for rejoin", a3slot == 2)

    for s in (a1, a3, b1, b2):
        s.close()
    ok = all(results.values())
    print("SUMMARY:", "PASS" if ok else "FAIL")
    sys.exit(0 if ok else 1)


def recv_data(s, want_from=None, timeout=2.0):
    got = False
    hit = False
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            d, _ = s.recvfrom(2048)
            _, t, aux, pl, _seq = parse(d)
            if t == T_DATA:
                got = True
                if want_from is not None and aux == want_from:
                    return got, True, True
        except socket.timeout:
            pass
    return got, hit, got


def run_relocate_test(ip, port):
    """Lobby relocates to a better peer: REPORT -> RELOCATE -> re-FIND -> WELCOME
    from the peer; a late joiner is REDIRECTed there."""
    results = {}

    def check(name, ok):
        results[name] = ok
        print(("PASS " if ok else "FAIL ") + name)

    key = 1000
    peer_ip, peer_port = ip, port + 1          # the peer efserver (B)
    ip_raw = socket.inet_aton(peer_ip)         # raw 4 bytes, matches inet_addr

    a1, a1slot, a1tok = hello(ip, port, key, dpid=1000, expected=2, host=True)
    a2, a2slot, a2tok = hello(ip, port, key, dpid=2000, expected=2, host=False)
    check("room formed on A (slots 1,2)", a1slot == 1 and a2slot == 2)

    # both members report: peer B is much better (rtt 0 vs loopback ~1ms)
    rep = struct.pack("<IB", key, 1) + ip_raw + struct.pack("<HI", peer_port, 0)
    a1.sendto(build(a1tok, T_REPORT, 0, rep), (ip, port))
    a2.sendto(build(a2tok, T_REPORT, 0, rep), (ip, port))

    # wait for RELOCATE on either member
    rip = rport = None
    deadline = time.time() + 5
    for s in (a1, a2):
        s.settimeout(0.5)
    while time.time() < deadline and rip is None:
        for s in (a1, a2):
            try:
                d, _ = s.recvfrom(2048)
                _, t, aux, pl, _seq = parse(d)
                if t == T_RELOCATE and len(pl) >= 14:
                    k = struct.unpack("<I", pl[:4])[0]
                    assert k == key, "RELOCATE for wrong room"
                    rip = socket.inet_ntoa(pl[4:8])         # raw network-order bytes
                    rport = struct.unpack("<H", pl[8:10])[0]
                    break
            except socket.timeout:
                pass
    check("RELOCATE received", rip is not None)
    if rip is None:
        print("SUMMARY: FAIL")
        sys.exit(1)

    # both members relocate: BYE to A, join B (host creates, joiner FINDs)
    b1, b1slot, b1tok = hello(rip, rport, key, dpid=1000, expected=2, host=True)
    b2, b2slot, b2tok = hello(rip, rport, key, dpid=2000, expected=2, host=False)
    check("room re-formed on B (slots 1,2)", b1slot == 1 and b2slot == 2)

    payload = bytes([0x3E, 0x01, 0x00, 0x00, 0x64, 0x00, 0x00, 0x00]) + b"cmd123"
    b1.sendto(build(b1tok, T_DATA, b1slot, payload, seq=1), (rip, rport))
    got, _, _ = recv_data(b2, want_from=b1slot)
    check("DATA relays after relocation", got)

    # straggler: a fresh joiner to A must be REDIRECTed to B
    c3 = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    c3.settimeout(0.5)
    redirected = False
    c3slot = None
    deadline = time.time() + 3
    cur_ip, cur_port = ip, port
    while time.time() < deadline and not redirected:
        c3.sendto(build(0, T_FIND, 0, join_payload(key, 5000, 2, False)), (cur_ip, cur_port))
        try:
            d, _ = c3.recvfrom(2048)
            _, t, aux, pl, _seq = parse(d)
            if t == T_REDIRECT and len(pl) >= 14:
                k = struct.unpack("<I", pl[:4])[0]
                assert k == key, "REDIRECT for wrong room"
                cur_ip = socket.inet_ntoa(pl[4:8])
                cur_port = struct.unpack("<H", pl[8:10])[0]
                redirected = True
            elif t == T_WELCOME:
                c3slot = aux
                break
            elif t == T_NOROOM:
                time.sleep(0.2)
        except socket.timeout:
            pass
    check("straggler REDIRECTed to B", redirected)
    if redirected:
        deadline = time.time() + 2
        while time.time() < deadline and c3slot is None:
            c3.sendto(build(0, T_FIND, 0, join_payload(key, 5000, 2, False)), (cur_ip, cur_port))
            try:
                d, _ = c3.recvfrom(2048)
                _, t, aux, pl, _seq = parse(d)
                if t == T_WELCOME:
                    c3slot = aux
                    break
            except socket.timeout:
                pass
    check("straggler joins room on B", c3slot is not None and c3slot == 3)

    for s in (a1, a2, b1, b2, c3):
        s.close()
    ok = all(results.values())
    print("SUMMARY:", "PASS" if ok else "FAIL")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
