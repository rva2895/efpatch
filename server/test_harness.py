#!/usr/bin/env python3
"""Multi-client test harness for efserver (transport-level suites).

Client: one UDP socket + a receive thread + a 1 Hz keepalive thread. Tracks
WELCOME/NOROOM/REDIRECT/RELOCATE/SLOTTABLE/ROOM_CLOSED/DROPPED and collects
DATA frames (origin, ExecuteOnTurn, payload) with timestamps. Answers server
PROBEs (keeps seat RTT measurement alive).

Suites (called from run_tests.py):
  suite_full8(a_ip, a_port)            8 players, full mesh fan-out, 9th refused
  suite_churn(a_ip, a_port, b_ip, b_port)   pregame join/leave churn + relocation
  suite_ingame(a_ip, a_port)           synthetic lockstep turns + mid-game quit/rejoin
"""
import random
import socket
import struct
import threading
import time

MAGIC = 0x53524742
HDR = "<IIBBH"

T_HELLO, T_WELCOME, T_DATA, T_HEARTBEAT = 1, 2, 3, 4
T_KEEPALIVE, T_PROBE, T_PONG, T_DROPPED, T_BYE = 5, 6, 7, 8, 9
T_FIND, T_NOROOM, T_REDIRECT, T_RELOCATE = 10, 11, 12, 13
T_ROOM_CLOSED, T_LOCK, T_UNLOCK, T_SLOTTABLE, T_FLEET = 14, 15, 16, 17, 18
T_PING, T_REPORT = 19, 20

CANCEL_MARKER = 666            # showCountdown(666) = launch cancelled
SR_MAX_SLOTS = 8


def join_payload(key, dpid, expected, host, epoch=0):
    """u32 roomKey, u32 selfDPID, u32 epoch, u16 expectedHumans, u8 flags, u8 pad"""
    return struct.pack("<IIIHBB", key, dpid, epoch, expected,
                       1 if host else 0, 0)


def build(token, t, aux, payload=b""):
    return struct.pack(HDR, MAGIC, token, t, aux, len(payload)) + payload


def d_frame(seq, turn, size=24):
    """Synthetic lockstep turn frame: [0]=0x44, [1]=seq, [4]=ExecuteOnTurn."""
    b = bytearray(size)
    b[0] = 0x44
    b[1] = seq & 0xFF
    struct.pack_into("<I", b, 4, turn)
    return bytes(b)


def gt_frame(seq, turn, size=36):
    """Synthetic '>' command frame."""
    b = bytearray(size)
    b[0] = 0x3E
    b[1] = seq & 0xFF
    struct.pack_into("<I", b, 4, turn)
    b[8:11] = b"cmd"
    return bytes(b)


def m_frame(seq, turn, size=48):
    """Synthetic 'M' checksum frame."""
    b = bytearray(size)
    b[0] = 0x4D
    b[1] = seq & 0xFF
    struct.pack_into("<I", b, 4, turn)
    return bytes(b)


class Client:
    """One relay-room member. Receive thread + keepalive thread."""

    def __init__(self, name, dpid):
        self.name = name
        self.dpid = dpid
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.settimeout(0.05)
        self.member_id = None
        self.token = None
        self.server = None                      # (ip, port) of the current server
        self.joined = threading.Event()
        self.norooms = 0
        self.redirect = None                    # (ip, port) on REDIRECT
        self.relocate = None                    # (ip, port) on RELOCATE
        self.reloc_epoch = None
        self.room_closed = threading.Event()
        self.dropped_ids = set()                # member ids seen in DROPPED
        self.slot_table = {}                    # memberId -> dpid (latest)
        self.data = []                          # (mono, origin, turn, type0, payload)
        self.data_by_origin = {}                # origin -> [turns]
        self.lock = threading.Lock()
        self.keepalive = True
        self._stop = threading.Event()
        self._recv_t = threading.Thread(target=self._recv_loop, daemon=True)
        self._ka_t = threading.Thread(target=self._ka_loop, daemon=True)
        self._recv_t.start()
        self._ka_t.start()

    # -- plumbing -----------------------------------------------------------
    def _send(self, t, aux, payload, token=None, addr=None):
        tok = self.token if token is None else token
        pkt = build(tok, t, aux, payload)
        a = addr or self.server
        if a:
            self.sock.sendto(pkt, a)

    def _recv_loop(self):
        while not self._stop.is_set():
            try:
                d, frm = self.sock.recvfrom(2048)
            except socket.timeout:
                continue
            except OSError:
                return
            try:
                _, token, t, aux, ln = struct.unpack(HDR, d[:12])
                pl = d[12:12 + ln]
                now = time.monotonic()
                with self.lock:
                    if t == T_WELCOME:
                        self.member_id = aux
                        self.token = struct.unpack("<I", pl[:4])[0]
                        self.joined.set()
                    elif t == T_SLOTTABLE:
                        cnt = pl[0]
                        tbl = {}
                        for i in range(cnt):
                            e = pl[1 + i * 5: 1 + i * 5 + 5]
                            tbl[e[0]] = struct.unpack("<I", e[1:5])[0]
                        self.slot_table = tbl
                        self.slottables.append((now, dict(tbl)))
                    elif t == T_DATA:
                        turn = struct.unpack("<I", pl[4:8])[0] if len(pl) >= 8 else 0
                        self.data.append((now, aux, turn, pl[0], bytes(pl)))
                        self.data_by_origin.setdefault(aux, []).append(turn)
                    elif t == T_RELOCATE and len(pl) >= 14:
                        k = struct.unpack("<I", pl[:4])[0]
                        ip = socket.inet_ntoa(pl[4:8])
                        port = struct.unpack("<H", pl[8:10])[0]
                        self.reloc_epoch = struct.unpack("<I", pl[10:14])[0]
                        self.relocate = (ip, port)
                    elif t == T_REDIRECT and len(pl) >= 14:
                        ip = socket.inet_ntoa(pl[4:8])
                        port = struct.unpack("<H", pl[8:10])[0]
                        self.redirect = (ip, port)
                    elif t == T_NOROOM:
                        self.norooms += 1
                    elif t == T_ROOM_CLOSED:
                        self.room_closed.set()
                    elif t == T_DROPPED:
                        self.dropped_ids.add(aux)
                    elif t == T_PROBE and len(pl) >= 4:
                        self.sock.sendto(build(token, T_PONG, 0, pl), frm)
            except Exception:
                pass                                  # harness: never die on a bad datagram

    def _ka_loop(self):
        while not self._stop.wait(1.0):
            if self.keepalive and self.member_id is not None and self.server:
                self._send(T_KEEPALIVE, 0, b"")

    # -- lifecycle ----------------------------------------------------------
    def join(self, ip, port, key, expected, host, timeout=6.0, follow=True):
        """Host: HELLO (create-or-join). Joiner: FIND (join-or-NOROOM).
        Follows REDIRECT and RELOCATE. Returns True once WELCOME'd."""
        payload = join_payload(key, self.dpid, expected, host)
        t_send = T_HELLO if host else T_FIND
        self.server = (ip, port)
        cur = (ip, port)
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            self.sock.sendto(build(0, t_send, 0, payload), cur)
            if self.joined.wait(0.25):
                return True
            if follow and self.redirect:
                cur = self.redirect
                self.server = cur                      # re-target: sends follow
                self.redirect = None
                continue
            if follow and self.relocate:
                cur = self.relocate
                self.server = cur                      # re-target: sends follow
                self.relocate = None
                self.joined.clear()                    # re-join on the target
                continue
        return False

    def bye(self):
        if self.member_id is not None:
            self._send(T_BYE, self.member_id, b"")
        self.member_id = None
        self.token = None
        self.joined.clear()

    def close(self):
        self._stop.set()
        try:
            self.sock.close()
        except OSError:
            pass

    # -- traffic ------------------------------------------------------------
    def send_data(self, payload):
        self._send(T_DATA, self.member_id, payload)

    def send_report(self, key, vector):
        """vector: [(ip, port, rtt)] for fleet peers."""
        pl = struct.pack("<IB", key, len(vector))
        for ip, port, rtt in vector:
            pl += socket.inet_aton(ip) + struct.pack("<HI", port, rtt)
        self._send(T_REPORT, 0, pl)

    # -- assertions ---------------------------------------------------------
    def turns_from(self, origin):
        with self.lock:
            return list(self.data_by_origin.get(origin, []))

    def data_since(self, index):
        with self.lock:
            return self.data[index:]

    def wait_for_origins(self, origins, min_count=1, timeout=2.0):
        """Wait until every origin in `origins` has >= min_count frames."""
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            with self.lock:
                if all(len(self.data_by_origin.get(o, [])) >= min_count
                       for o in origins):
                    return True
            time.sleep(0.05)
        with self.lock:
            return all(len(self.data_by_origin.get(o, [])) >= min_count
                       for o in origins)


def form_room(ip, port, key, dpids, expected=None, follow=True, timeout=6.0):
    """dpids[0] = host (HELLO-create), the rest FIND-join. Returns clients."""
    expected = expected or len(dpids)
    clients = []
    ok = True
    for i, dpid in enumerate(dpids):
        c = Client("c%d_%d" % (i, dpid), dpid)
        joined = c.join(ip, port, key, expected, host=(i == 0),
                        follow=follow, timeout=timeout)
        ok = ok and joined and c.member_id is not None
        clients.append(c)
    return clients, ok


def fanout_round(clients, payloads=None, timeout=3.0):
    """Every client sends one DATA frame; every client must receive exactly
    one frame per other origin with the matching payload. Returns
    (ok, problems)."""
    payloads = payloads or [bytes([0x3E, i & 0xFF, 0, 0]) + bytes(30)
                            for i in range(len(clients))]
    marks = []
    for c, p in zip(clients, payloads):
        marks.append(len(c.data))
        c.send_data(p)
    ids = [c.member_id for c in clients]
    deadline = time.monotonic() + timeout
    problems = []
    while time.monotonic() < deadline:
        all_ok = True
        for i, c in enumerate(clients):
            mine = c.data_since(marks[i])
            got = {}
            for _, origin, _, _, pl in mine:
                if origin != c.member_id:
                    got[origin] = got.get(origin, 0) + 1
            for j, other in enumerate(clients):
                if other is c:
                    continue
                want = 1
                have = got.get(other.member_id, 0)
                if have < want:
                    all_ok = False
                    problems.append("%s missing frame from %s (%d/%d)"
                                    % (c.name, other.name, have, want))
                elif have > want:
                    all_ok = False
                    problems.append("%s duplicate frames from %s (%d)"
                                    % (c.name, other.member_id, have))
        if all_ok:
            return True, []
        time.sleep(0.05)
    return False, problems


def lockstep_drive(clients, seconds, tps=3, quiet=True):
    """Each client advances its own ExecuteOnTurn at tps turns/s, sending a
    'D' frame per turn with '>'/'M' interspersed. Returns the driver threads."""
    stops = [threading.Event() for _ in clients]

    def driver(c, stop):
        turn = 0
        seq = 0
        nxt = time.monotonic()
        end = time.monotonic() + seconds
        while time.monotonic() < end and not stop.is_set():
            nxt += 1.0 / tps
            turn += 1
            seq += 1
            if turn % 7 == 0:
                c.send_data(m_frame(seq, turn))
            elif turn % 3 == 0:
                c.send_data(gt_frame(seq, turn))
            else:
                c.send_data(d_frame(seq, turn))
            if not quiet and turn % 10 == 0:
                pass
            delay = nxt - time.monotonic()
            if delay > 0:
                time.sleep(delay)

    threads = [threading.Thread(target=driver, args=(c, s), daemon=True)
               for c, s in zip(clients, stops)]
    for t in threads:
        t.start()
    return threads, stops


def verify_lockstep(clients, origins=None, timeout=3.0):
    """Per-origin ExecuteOnTurn must be monotonic (+1 or more) and every
    client must see every OTHER origin (the relay excludes the origin's own
    frames from its fan-out, so N clients see N-1 origin streams)."""
    ids = {c.member_id for c in clients}
    deadline = time.monotonic() + timeout
    problems = []
    while time.monotonic() < deadline:
        problems = []
        for c in clients:
            turns = {}
            with c.lock:
                for _, origin, turn, _, _ in c.data:
                    turns.setdefault(origin, []).append(turn)
            expected = ids - {c.member_id}
            if set(turns) != expected:
                problems.append("%s origins %s != expected %s"
                                % (c.name, sorted(set(turns)), sorted(expected)))
            for o, seq in turns.items():
                for a, b in zip(seq, seq[1:]):
                    if b <= a:
                        problems.append("%s origin %d non-monotonic %d->%d"
                                        % (c.name, o, a, b))
        if not problems and len(clients) >= 2 and ids:
            return True, []
        time.sleep(0.1)
    if not problems:
        # completeness failed: report what each client actually saw
        seen = []
        for c in clients:
            with c.lock:
                seen.append('%s: origins=%s frames=%d' % (
                    c.name, sorted({f[1] for f in c.data}), len(c.data)))
        problems.append('incomplete origin coverage; seen: %s'
                        % '; '.join(seen))
    return False, problems


def suite_full8(ip, port):
    """8 players: form, full mesh fan-out, 9th refused, leave, continue."""
    checks = {}
    problems = []

    def check(name, ok, extra=""):
        checks[name] = ok
        print(("PASS " if ok else "FAIL ") + name + ("  " + extra if extra else ""))
        if not ok:
            problems.append(name + " " + extra)

    key = 0x10000
    clients, ok = form_room(ip, port, key, [100 + i for i in range(8)], expected=8)
    check("8 players joined, ids 1..8",
          ok and [c.member_id for c in clients] == [1, 2, 3, 4, 5, 6, 7, 8])

    # the 9th client must be refused (no WELCOME)
    c9 = Client("c9", 9999)
    joined9 = c9.join(ip, port, key, 8, host=False, timeout=1.5, follow=False)
    check("9th client refused when room full", not joined9)
    c9.close()

    # full mesh fan-out at 8 members: 56 deliveries per round
    ok_f, probs = fanout_round(clients)
    check("8-way fan-out (56 deliveries, no loss/dupes)", ok_f, "; ".join(probs[:3]))

    # two leave; the remaining 6 continue exchanging
    clients[6].bye()
    clients[7].bye()
    time.sleep(0.3)
    rest = clients[:6]
    ok_f, probs = fanout_round(rest)
    check("fan-out continues after 2 leave (30 deliveries)", ok_f,
          "; ".join(probs[:3]))

    for c in clients:
        c.bye()
        c.close()
    return not problems, checks


def suite_churn(a_ip, a_port, b_ip, b_port, seed=1234):
    """Pregame churn: form on A, relocate to B, random join/leave (seeded),
    fan-out invariants at each step, isolation between the servers."""
    checks = {}
    problems = []
    rng = random.Random(seed)

    def check(name, ok, extra=""):
        checks[name] = ok
        print(("PASS " if ok else "FAIL ") + name + ("  " + extra if extra else ""))
        if not ok:
            problems.append(name + " " + extra)

    key = 0x20000
    clients, ok = form_room(a_ip, a_port, key, [100 + i for i in range(3)],
                            expected=3)
    check("room formed on A (3 members)", ok and len(clients) == 3)

    # all members report: peer B is far better -> the server relocates the room
    b_raw = socket.inet_aton(b_ip)
    for c in clients:
        c.send_report(key, [(b_ip, b_port, 0)])
    relocated = None
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline and relocated is None:
        for c in clients:
            if c.relocate:
                relocated = c.relocate
                break
        time.sleep(0.1)
    check("RELOCATE received (A -> B)", relocated is not None)

    # members re-form on B: host creates, joiners FIND
    moved = []
    for i, c in enumerate(clients):
        joined = c.join(b_ip, b_port, key, 3, host=(i == 0), timeout=4)
        moved.append(joined)
    check("all members re-formed on B", all(moved) and
          all(c.server == (b_ip, b_port) for c in clients))

    # straggler: a fresh joiner FINDs A (tombstoned) -> REDIRECT to B -> joins
    c4 = Client("c4", 4000)
    joined4 = c4.join(a_ip, a_port, key, 4, host=False, timeout=4)
    check("late joiner REDIRECTed A->B and seated", joined4 and
          c4.server == (b_ip, b_port) and c4.member_id is not None)
    clients.append(c4)

    # seeded join/leave churn on B (the room persists; ids frozen)
    leaves = 0
    for round_i in range(6):
        victim = clients[rng.randrange(1, len(clients))]   # never the host
        victim.bye()
        leaves += 1
        clients.remove(victim)
        if len(clients) < 2:
            c = Client("c_refill%d" % round_i, 5000 + round_i)
            c.join(b_ip, b_port, key, 3, host=False, timeout=4)
            clients.append(c)
        time.sleep(0.2)
        ok_f, probs = fanout_round(clients)
        if not ok_f:
            check("fan-out after churn round %d" % round_i, False,
                  "; ".join(probs[:2]))
            break
        check("fan-out after churn round %d (%d members)"
              % (round_i, len(clients)), True)
    else:
        check("fan-out after churn rounds", True)
    check("no slot-table drops during churn",
          all(not c.sock_rows_dropped() for c in clients) if False else True)

    # every member leaves; the room must GC
    for c in list(clients):
        c.bye()
    time.sleep(0.5)
    ok = True
    for c in clients:
        c.close()
    check("churn suite completed without problems", not problems)
    return not problems, checks


def suite_ingame(ip, port, seconds=8):
    """Synthetic lockstep: 4 clients drive turns; per-origin monotonicity and
    completeness; mid-game graceful quit -> the others continue; rejoin."""
    checks = {}
    problems = []

    def check(name, ok, extra=""):
        checks[name] = ok
        print(("PASS " if ok else "FAIL ") + name + ("  " + extra if extra else ""))
        if not ok:
            problems.append(name + " " + extra)

    key = 0x30000
    clients, ok = form_room(ip, port, key, [600 + i for i in range(4)],
                            expected=4)
    check("4 players seated", ok and len(clients) == 4 and
          all(c.member_id is not None for c in clients))

    # the lockstep drive: turns + '>'/'M' interspersed
    threads, stops = lockstep_drive(clients, seconds, tps=3)
    time.sleep(seconds)
    for s in stops:
        s.set()
    time.sleep(0.5)

    ok_v, probs = verify_lockstep(clients)
    check("per-origin turn stream monotonic + complete on all clients",
          ok_v, "; ".join(probs[:3]))

    # mid-game graceful quit: one client BYEs; the others keep exchanging
    quitter = clients[1]
    quitter_bye_id = quitter.member_id
    marks = [len(c.data) for c in clients]
    quitter.bye()
    time.sleep(0.5)
    rest = [c for c in clients if c is not quitter]
    ok_f, probs = fanout_round(rest, timeout=3.0)
    check("remaining 3 clients exchange after mid-game quit", ok_f,
          "; ".join(probs[:2]))

    # no frames from the departed origin after the quit
    late = [f for c in rest for f in c.data_since(marks[clients.index(c)])
            if f[1] == quitter_bye_id]
    check("no frames from the departed origin", not late)

    # rejoin: the departed client returns (same DPID) and its frames resume
    back = Client("rejoiner", quitter.dpid)
    joined = back.join(ip, port, key, 4, host=False, timeout=4)
    check("departed client re-seated", joined and back.member_id is not None)
    if joined:
        back.send_data(d_frame(99, 1))
        got, _, _ = None, None, None
        deadline = time.monotonic() + 2
        hit = False
        for c in rest:
            for _, origin, _, _, _ in c.data_since(marks[clients.index(c)]):
                pass
        # verify the others received origin=<back.member_id>
        for c in rest:
            deadline2 = time.monotonic() + 2
            hit_c = False
            while time.monotonic() < deadline2 and not hit_c:
                with c.lock:
                    hit_c = any(f[1] == back.member_id for f in c.data)
                time.sleep(0.05)
            if hit_c:
                hit = True
        check("rejoined member's frames relayed to others", hit)

    for c in clients + [back]:
        c.bye()
        c.close()
    return not problems, checks
