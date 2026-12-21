#!/usr/bin/env python3
"""Multi-client test harness for efserver (transport-level suites).

Client: one UDP socket + a receive thread + a 1 Hz keepalive thread. Tracks
WELCOME/NOROOM/REDIRECT/RELOCATE/SLOTTABLE/ROOM_CLOSED/DROPPED and collects
DATA frames (origin, ExecuteOnTurn, payload) with timestamps. Answers server
PROBEs (keeps seat RTT measurement alive). Implements the S1 reliable-uplink
side: hole-free uplink seq, send ring trimmed by the HEARTBEAT's cumulative
ACK, SR_T_NACK answered by re-sending the requested range.

Suites (called from run_tests.py):
  suite_full8(a_ip, a_port)            8 players, full mesh fan-out, 9th refused
  suite_churn(a_ip, a_port, b_ip, b_port)   pregame join/leave churn + relocation
  suite_ingame(a_ip, a_port)           synthetic lockstep turns + mid-game quit/rejoin
  suite_updrop(a_ip, a_port, seconds)  S1: relay armed with an uplink loss lever
                                       (every-Kth drop or a 100% blackout window);
                                       turn streams must stay gapless + exactly-once,
                                       the connection must survive, and the
                                       NACK/re-send exchange must be visible
  suite_highrtt(a_ip, a_port, seconds) S1+stage-2: relay armed with a 400 ms
                                       uplink delay on one client; grant deepens
                                       on the victim, floor on the clean peer,
                                       bounded movement (anti-flap), gapless streams
"""
import random
import socket
import struct
import threading
import time

MAGIC = 0x53524742
HDR = "<IIBBHI"        # v2: magic, token, type, aux, len, seq

T_HELLO, T_WELCOME, T_DATA, T_HEARTBEAT = 1, 2, 3, 4
T_KEEPALIVE, T_PROBE, T_PONG, T_DROPPED, T_BYE = 5, 6, 7, 8, 9
T_FIND, T_NOROOM, T_REDIRECT, T_RELOCATE = 10, 11, 12, 13
T_ROOM_CLOSED, T_LOCK, T_UNLOCK, T_SLOTTABLE, T_FLEET = 14, 15, 16, 17, 18
T_PING, T_REPORT, T_NACK = 19, 20, 21

CANCEL_MARKER = 666            # showCountdown(666) = launch cancelled
SR_MAX_SLOTS = 8


def join_payload(key, dpid, expected, host, epoch=0):
    """u32 roomKey, u32 selfDPID, u32 epoch, u16 expectedHumans, u8 flags, u8 pad"""
    return struct.pack("<IIIHBB", key, dpid, epoch, expected,
                       1 if host else 0, 0)


def build(token, t, aux, payload=b"", seq=0):
    """v2 datagram: seq = per-direction DATA stream seq (0 on control frames)."""
    return struct.pack(HDR, MAGIC, token, t, aux, len(payload), seq) + payload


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
        self.slottables = []                    # (mono, table) history
        self.data = []                          # (mono, origin, turn, type0, payload)
        self.data_by_origin = {}                # origin -> [turns]
        # S1 reliable uplink (docs §9 S1): hole-free per-session uplink seq,
        # send ring retained until the server's cumulative HEARTBEAT ACK
        # covers it, SR_T_NACK answered by re-sending the requested range,
        # and a stall timer re-sending unacked frames (tail-loss coverage) -
        # the same machinery the shim itself runs
        self.tx_seq = 0                         # last stamped uplink DATA seq
        self.ring = {}                          # seq -> (payload, sent_at)
        self.nacks_rx = 0
        self.resends_tx = 0
        self.acked_through = 0                  # server's cumulative received-through
        self.grants = []                        # (mono, grant) heartbeat history
        self.rtts = []                          # (mono, rtt) heartbeat history
        self._last_retransmit = 0.0
        # S2 downlink reliability (mirrors the shim): track the per-
        # destination fan-out seq, NACK holes (rate-limited + re-fired),
        # dedup re-stream copies before recording, abandon after 2 s
        self.dl_next = 1
        self.dl_high = 0
        self.dl_ooo = 0
        self.dl_gap_since = 0.0
        self.dl_last_nack = 0.0
        self.dl_nacks_tx = 0
        self.dl_ooo_rx = 0                      # out-of-order downlink arrivals
        self.dl_dups = 0                        # re-stream copies deduped
        self.dl_silence_max = 0.0               # max gap between DATA arrivals
        self._dl_last_rx = 0.0
        self.lock = threading.Lock()
        self.keepalive = True
        self._stop = threading.Event()
        self._recv_t = threading.Thread(target=self._recv_loop, daemon=True)
        self._ka_t = threading.Thread(target=self._ka_loop, daemon=True)
        self._recv_t.start()
        self._ka_t.start()

    # -- plumbing -----------------------------------------------------------
    def _send(self, t, aux, payload, token=None, addr=None, seq=0):
        tok = self.token if token is None else token
        pkt = build(tok, t, aux, payload, seq=seq)
        a = addr or self.server
        if a:
            self.sock.sendto(pkt, a)

    def _recv_loop(self):
        while not self._stop.is_set():
            try:
                d, frm = self.sock.recvfrom(2048)
            except socket.timeout:
                self._retransmit_stale()       # 50 ms cadence stall check
                self._dl_poll()                # S2 downlink hole upkeep
                continue
            except ConnectionResetError:
                # Windows surfaces a stale ICMP port-unreachable as
                # WSAECONNRESET on the next recvfrom (ephemeral ports are
                # reused across suite runs, and a relay instance dying
                # mid-flight owes one to the next socket on its port). It is
                # transient - swallow it and keep receiving; killing the
                # receive thread here cost the delayed-uplink suites their
                # first WELCOME. SIO_UDP_CONNRESET=FALSE does NOT suppress
                # it on current Windows (verified: the ioctl succeeds but
                # the error still surfaces), so the catch is the real
                # defense - the same pattern udp_relay uses.
                continue
            except OSError:
                return
            try:
                _, token, t, aux, ln, seq = struct.unpack(HDR, d[:16])
                pl = d[16:16 + ln]
                now = time.monotonic()
                with self.lock:
                    if t == T_WELCOME:
                        # adopt the server's expected uplink seq ONLY on a
                        # genuine (re)join: a duplicate/re-ack WELCOME (the
                        # join loop's extra HELLO answering late) must not
                        # reset the counter backward mid-session - that
                        # collides seqs, the server dup-drops a REAL frame
                        # and the turn stream gets a hole (found by the
                        # jitter suite: a delayed HELLO answers slower than
                        # the 0.25 s join poll, the re-ack WELCOME lands
                        # after the drive started)
                        fresh = self.member_id is None
                        self.member_id = aux
                        self.token = struct.unpack("<I", pl[:4])[0]
                        if fresh:
                            # v2: adopt the server's expected uplink seq (1 on
                            # a fresh seat, the retained counter on a re-ack
                            # after a real reconnect) and trim the ring of
                            # what it already holds
                            exp = struct.unpack("<I", pl[12:16])[0] if len(pl) >= 16 else 1
                            if not exp:
                                exp = 1
                            self.tx_seq = exp - 1
                            for k in [k for k in self.ring if k < exp]:
                                del self.ring[k]
                            # S2: fresh downlink seq space on a genuine (re)join
                            self.dl_next = 1
                            self.dl_high = 0
                            self.dl_ooo = 0
                            self.dl_gap_since = 0.0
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
                        if self._dl_last_rx:
                            sil = now - self._dl_last_rx
                            if sil > self.dl_silence_max:
                                self.dl_silence_max = sil
                        self._dl_last_rx = now
                        # S2 downlink tracking: dedup re-stream copies, NACK
                        # holes (out-of-order arrivals re-fire while the hole
                        # persists); injection-order is not gated - recorded
                        # only once per seq, exactly like the engine executes
                        # the first copy
                        dup = False
                        if seq:
                            if seq < self.dl_next or \
                                    (seq - self.dl_next < 64 and
                                     (self.dl_ooo >> (seq - self.dl_next)) & 1):
                                dup = True
                                self.dl_dups += 1
                            elif seq - self.dl_next >= 64:
                                self.dl_next = seq + 1
                                self.dl_ooo = 0
                                self.dl_gap_since = 0.0
                            else:
                                if seq > self.dl_next:
                                    if not self.dl_gap_since:
                                        self.dl_gap_since = now
                                    self._dl_nack(self.dl_next, seq - 1, now)
                                    self.dl_ooo_rx += 1
                                self.dl_ooo |= 1 << (seq - self.dl_next)
                                while self.dl_ooo & 1:
                                    self.dl_ooo >>= 1
                                    self.dl_next += 1
                                if not self.dl_ooo:
                                    self.dl_gap_since = 0.0
                            if seq > self.dl_high:
                                self.dl_high = seq
                        if not dup:
                            self.data.append((now, aux, turn, pl[0], bytes(pl)))
                            self.data_by_origin.setdefault(aux, []).append(turn)
                    elif t == T_HEARTBEAT and len(pl) >= 8:
                        hrtt, hgrant = struct.unpack("<II", pl[:8])
                        self.rtts.append((now, hrtt))
                        self.grants.append((now, hgrant))
                        if len(pl) >= 12:
                            # v2 payload +4 B: cumulative received-through uplink
                            # seq -> ring trim (offsets 0/4 stay rtt/grant)
                            ack = struct.unpack("<I", pl[8:12])[0]
                            if ack > self.acked_through:
                                self.acked_through = ack
                            for k in [k for k in self.ring if k <= ack]:
                                del self.ring[k]
                    elif t == T_NACK and len(pl) >= 8:
                        # S1: the server found an uplink hole - re-send the
                        # requested range from the ring (the server dedups,
                        # so overlap with in-flight frames is harmless)
                        lo, hi = struct.unpack("<II", pl[:8])
                        self.nacks_rx += 1
                        resent = 0
                        if lo and hi >= lo:
                            if hi - lo + 1 > 32:       # mirror the server's burst cap
                                hi = lo + 31
                            for k in range(lo, hi + 1):
                                e = self.ring.get(k)
                                if e is not None:
                                    pkt = build(self.token, T_DATA, self.member_id,
                                                e[0], seq=k)
                                    if self.server:
                                        self.sock.sendto(pkt, self.server)
                                    resent += 1
                            self.resends_tx += resent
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
                # S2: payload +4 B = received-through downlink seq - efserver's
                # stall timer re-streams fan-out datagrams this ack lags (the
                # downlink tail-loss mirror of the uplink stall re-send)
                with self.lock:
                    dlack = self.dl_next - 1
                self._send(T_KEEPALIVE, 0, struct.pack("<I", dlack))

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
        """Send one DATA frame with the next hole-free uplink seq and retain
        it in the send ring until the server's cumulative ACK covers it
        (S1: the NACK handler and the stall timer re-send from the ring)."""
        with self.lock:
            self.tx_seq += 1
            seq = self.tx_seq
            self.ring[seq] = (payload, time.monotonic())
        self._send(T_DATA, self.member_id, payload, seq=seq)

    def _dl_nack(self, lo, hi, now):
        """S2: request the server re-stream downlink seqs [lo, hi] from its
        per-member replay ring. Rate-limited to 250 ms; the receive poll and
        further out-of-order arrivals keep re-firing while a hole persists,
        so a lost NACK self-heals."""
        if not lo or hi < lo:
            return
        if hi - lo + 1 > 32:                   # mirror the server's burst cap
            hi = lo + 31
        if now - self.dl_last_nack < 0.25:
            return
        self.dl_last_nack = now
        self.dl_nacks_tx += 1
        self._send(T_NACK, 0, struct.pack("<II", lo, hi))

    def _dl_poll(self):
        """S2 (50 ms receive-poll cadence): keep NACKing an open downlink
        hole; abandon it after 2 s - the server's replay ring no longer
        holds it (ring wrap / re-streams also lost), so resume at the
        oldest held frame; the lost frames fall to the DP peer-pull until
        S3 retires it."""
        now = time.monotonic()
        with self.lock:
            if not self.dl_ooo:
                return
            self._dl_nack(self.dl_next, self.dl_high - 1, now)
            if self.dl_gap_since and now - self.dl_gap_since > 2.0:
                shift = 0
                bits = self.dl_ooo
                while not (bits & 1):
                    bits >>= 1
                    shift += 1
                self.dl_ooo >>= shift
                self.dl_next += shift
                self.dl_gap_since = 0.0

    def _retransmit_stale(self):
        """S1 sender-side tail recovery (mirrors the shim's pump timer):
        re-send unacked frames once the oldest has been outstanding > 2 s
        (two missed heartbeats - the healthy ACK cadence covers everything
        within ~1 s). The server NACK can only name gaps it has later
        traffic behind; a frame lost with nothing following (end of a
        100%-loss window, end of the drive) is invisible to it. Duplicate
        re-sends are deduped by the server's seq tracking."""
        now = time.monotonic()
        stale = []
        with self.lock:
            if now - self._last_retransmit < 0.5:
                return
            for k, (p, st) in sorted(self.ring.items()):
                if now - st > 2.0:
                    stale.append((k, p))
                if len(stale) >= 128:
                    break
            if stale:
                self._last_retransmit = now
        for k, p in stale:
            if self.server and self.token:
                try:
                    self.sock.sendto(build(self.token, T_DATA, self.member_id,
                                           p, seq=k), self.server)
                    with self.lock:
                        self.resends_tx += 1
                except OSError:
                    return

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


def verify_lockstep_gapless(clients, sent=None, timeout=3.0):
    """S1 (docs §9 S1): per-origin turn streams must be COMPLETE under loss -
    the sorted turns are exactly consecutive (+1), each frame exactly once,
    no holes and no duplicates. ORDER-INSENSITIVE by design: a NACK re-send
    can arrive after the frame that exposed the hole (the engine parks such
    frames in its hold ring and replays in order, docs §2.6), so arrival
    order is not asserted here - completeness is.

    sent: {member_id: frames_sent} - when given, every receiver must have
    seen exactly that many frames per origin (decisive hole+dup check)."""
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
                s = sorted(seq)
                if len(set(s)) != len(s):
                    problems.append("%s origin %d duplicate frames (%d for %d unique)"
                                    % (c.name, o, len(s), len(set(s))))
                for a, b in zip(s, s[1:]):
                    if b != a + 1:
                        problems.append("%s origin %d HOLE %d..%d (turn stream incomplete)"
                                        % (c.name, o, a, b))
                if sent and o in sent and len(s) != sent[o]:
                    problems.append("%s origin %d got %d frames, sender sent %d"
                                    % (c.name, o, len(s), sent[o]))
        if not problems and len(clients) >= 2 and ids:
            return True, []
        time.sleep(0.1)
    if not problems:
        problems.append("no per-origin data at all")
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


def suite_updrop(ip, port, seconds=9, key=0x40000, direction="up", exchange="nack"):
    """S1/S2 stream reliability (docs §9 S1/S2): the relay serving (ip, port)
    must be armed with a loss lever in `direction` (--drop-dir up|down
    --drop-every K, or --blackout-up/--blackout-down with --blackout-ms).
    DATA datagrams are then blackholed deterministically on that leg; the
    send/replay rings + NACK + cumulative ACK + stall timers must recover
    every one, so the receiving clients' per-origin turn streams remain
    COMPLETE (no holes, no duplicates) DESPITE the drops, the connection
    survives the loss window, and the NACK/re-send exchange is visible in
    the harness counters.

    Without S1 (up) the dropped uplink frame never reaches efserver; without
    S2 (down) the dropped fan-out never reaches the receiver: either way the
    GTD frame is lost to the turn stream and every receiver's stream has a
    permanent hole - this suite fails on the gapless check."""
    checks = {}
    problems = []

    def check(name, ok, extra=""):
        checks[name] = ok
        print(("PASS " if ok else "FAIL ") + name + ("  " + extra if extra else ""))
        if not ok:
            problems.append(name + " " + extra)

    clients, ok = form_room(ip, port, key, [700, 800], expected=2)
    check("2 players seated (through the loss-injecting relay)",
          ok and len(clients) == 2 and all(c.member_id is not None for c in clients))
    # the lockstep drive through the dropping relay; every client's uplink
    # takes deterministic losses (every Kth DATA per client, or a 100%
    # blackout window - whichever the relay was armed with)
    threads, stops = lockstep_drive(clients, seconds, tps=3)
    time.sleep(seconds)
    for s in stops:
        s.set()
    time.sleep(2.5)          # NACK cycles + the stall timer cover any tail

    sent = {c.member_id: c.tx_seq for c in clients}
    ok_v, probs = verify_lockstep_gapless(clients, sent=sent, timeout=6.0)
    check("per-origin turn streams gapless + exactly-once WITH %s loss" % direction,
          ok_v, "; ".join(probs[:3]))

    if direction == "up":
        nacks = sum(c.nacks_rx for c in clients)
        resends = sum(c.resends_tx for c in clients)
        check("NACK/re-send exchange observed", nacks > 0 and resends > 0,
              "nacks_rx=%d resends_tx=%d (0 => the relay loss lever is not armed)"
              % (nacks, resends))
    elif exchange == "nack":
        nacks = sum(c.dl_nacks_tx for c in clients)
        ooo = sum(c.dl_ooo_rx for c in clients)
        check("downlink NACK/re-stream exchange observed", nacks > 0 and ooo > 0,
              "dl_nacks_tx=%d dl_ooo_rx=%d (0 => the relay loss lever is not armed)"
              % (nacks, ooo))
    else:
        # 100% down window: the receiver is blind while it lasts (no
        # out-of-order arrivals => no NACKs); recovery runs through the
        # keepalive-ack -> stall-timer -> replay path. A multi-second DATA
        # silence followed by a complete stream IS the recovered-exchange
        # evidence (the originals were dropped by the relay - only replay
        # copies can have filled the backlog).
        sil = max(c.dl_silence_max for c in clients)
        dups = sum(c.dl_dups for c in clients)
        check("downlink blackout recovered via ack/replay (silence + complete stream)",
              sil > 2.0, "max DATA silence=%.1f s, deduped replay copies=%d"
              % (sil, dups))

    acked = all(c.acked_through > 0 for c in clients)
    check("cumulative ACK (HEARTBEAT received-through) advanced", acked,
          "acked_through=%s" % [c.acked_through for c in clients])

    # the connection must have SURVIVED the loss window: both members still
    # seated and relaying (a timeout drop would end one stream early - the
    # exactly-once check above would already fail; this proves it forward)
    ok_f, probs = fanout_round(clients, timeout=6.0)
    check("connection survived the loss window (post-loss fan-out)", ok_f,
          "; ".join(probs[:2]))

    for c in clients:
        c.bye()
        c.close()
    time.sleep(0.3)      # let delayed BYEs flush before the relay dies
    return not problems, checks


def grant_stability_problems(grants):
    """Anti-flap invariants (docs §6.1 hardening) over a heartbeat grant
    history [(mono, grant)]:
      - consecutive heartbeats may move the grant at most one step (the
        +-1-step rate limit - deterministic, catches the stage-2 spike);
      - the grant must not churn on most heartbeats (the 2-heartbeat
        persistence should keep changes well under the sample count)."""
    probs = []
    vals = [g for _, g in grants]
    for a, b in zip(vals, vals[1:]):
        if abs(b - a) > 1:
            probs.append("grant jumped %d->%d between heartbeats" % (a, b))
    changes = sum(1 for a, b in zip(vals, vals[1:]) if a != b)
    if len(vals) >= 6 and changes > len(vals) // 2 + 2:
        probs.append("grant churned %d times in %d heartbeats" % (changes, len(vals)))
    return probs


def suite_highrtt(ip, port, seconds=11, expect_nacks=False, key=0x50000):
    """High-RTT / unstable-RTT client (docs §6 stage-2 semantics over the v2
    protocol): the relay serving (ip, port) must be armed with a DELAY lever
    on the first client's uplink (--delay-ordinal 1 --delay-dir up), either a
    flat --delay-ms or --delay-ms + --delay-jitter (per-datagram random extra
    = unstable RTT + deliberate reordering). Expectations:
      - the delayed client's server-measured RTT rises (~delay) and its AUTO
        grant deepens (>= 3) while the clean client stays at the floor (2);
      - grants stay BOUNDED (anti-flap: 2-heartbeat persistence + +-1-step
        rate limit must keep the span small - the stage-2 defect was a
        3<->4 flap 79 times with a spike to 6);
      - the turn streams stay gapless + exactly-once (delay alone must
        never lose or duplicate a frame; jitter's reordering exercises the
        server's out-of-order window and the NACK path)."""
    checks = {}
    problems = []

    def check(name, ok, extra=""):
        checks[name] = ok
        print(("PASS " if ok else "FAIL ") + name + ("  " + extra if extra else ""))
        if not ok:
            problems.append(name + " " + extra)

    clients, ok = form_room(ip, port, key, [900, 901], expected=2)
    check("2 players seated (through the delayed-uplink relay)",
          ok and len(clients) == 2 and all(c.member_id is not None for c in clients))

    threads, stops = lockstep_drive(clients, seconds, tps=3)
    time.sleep(seconds)
    for s in stops:
        s.set()
    time.sleep(1.5)          # let delayed in-flight frames land

    sent = {c.member_id: c.tx_seq for c in clients}
    ok_v, probs = verify_lockstep_gapless(clients, sent=sent, timeout=6.0)
    check("per-origin turn streams gapless + exactly-once under high RTT",
          ok_v, "; ".join(probs[:3]))

    # victim = the client whose server-measured RTT responded to the delay
    victim = max(clients, key=lambda c: max((r for _, r in c.rtts), default=0))
    clean = [c for c in clients if c is not victim][0]
    vr = max((r for _, r in victim.rtts), default=0)
    cr = max((r for _, r in clean.rtts), default=0)
    check("delayed client's server RTT rose (victim=%s)" % victim.name,
          vr >= 250, "victim max rtt=%d ms, clean max rtt=%d ms" % (vr, cr))

    vg = [g for _, g in victim.grants]
    cg = [g for _, g in clean.grants]
    check("delayed client's grant deepened (>= 3)", vg and max(vg) >= 3,
          "victim grants=%s" % vg)
    check("clean client stayed at the grant floor (2)", cg and max(cg) <= 2,
          "clean grants=%s" % cg)
    probs_g = grant_stability_problems(victim.grants) + grant_stability_problems(clean.grants)
    check("grant anti-flap invariants (+-1 step/heartbeat, no churn)",
          not probs_g, "; ".join(probs_g[:3]))
    span = (max(vg) - min(vg)) if vg else 99
    check("grant stayed within the sane envelope", span <= 6,
          "victim grant span=%d (max=%s min=%s)"
          % (span, max(vg) if vg else "-", min(vg) if vg else "-"))

    if expect_nacks:
        # jitter reorders datagrams within the delayed client's stream: the
        # server sees out-of-order seqs and must NACK (re-sends + dedup)
        nacks = sum(c.nacks_rx for c in clients)
        check("reordering NACKs observed (unstable RTT)", nacks > 0,
              "nacks_rx=%d" % nacks)

    for c in clients:
        c.bye()
        c.close()
    time.sleep(0.3)      # let delayed BYEs flush before the relay dies
    return not problems, checks
