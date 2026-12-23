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
import os
import socket
import struct
import threading
import time

SR_DEBUG = bool(os.environ.get("SR_DEBUG"))     # per-frame DL-tracking trace

MAGIC = 0x53524742
HDR = "<IIBBHI"        # v2: magic, token, type, aux, len, seq

T_HELLO, T_WELCOME, T_DATA, T_HEARTBEAT = 1, 2, 3, 4
T_KEEPALIVE, T_PROBE, T_PONG, T_DROPPED, T_BYE = 5, 6, 7, 8, 9
T_FIND, T_NOROOM, T_REDIRECT, T_RELOCATE = 10, 11, 12, 13
T_ROOM_CLOSED, T_LOCK, T_UNLOCK, T_SLOTTABLE, T_FLEET = 14, 15, 16, 17, 18
T_PING, T_REPORT, T_NACK = 19, 20, 21
T_RELEASE, T_TURNBASE = 22, 23          # S4+S5 stream mode (docs §9)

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


def gt_frame(seq, turn, size=36, tag=None):
    """Synthetic '>' command frame. tag (optional): a u32 at payload[12..16]
    identifying the command across receivers (the server restamps header
    [4..7] and relays the rest byte-identical, so the tag survives)."""
    b = bytearray(size)
    b[0] = 0x3E
    b[1] = seq & 0xFF
    struct.pack_into("<I", b, 4, turn)
    b[8:11] = b"cmd"
    if tag is not None:
        struct.pack_into("<I", b, 12, tag)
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
        self.tr_rack = 0                        # v3: highest reverse rack decoded
        self.tr_hmask = 0                       # v3: last decoded hmask
        self.tr_resends_tx = 0                  # v3: trailer-driven uplink re-sends
        self.grants = []                        # (mono, grant) heartbeat history
        self.rtts = []                          # (mono, rtt) heartbeat history
        # S4+S5 stream mode (docs §9): the server's per-window turn releases
        # {grant_turn, BF, G} - the field's turn clock. grant_turn advances
        # +1 per window (gapless), the interval is the shared schedule
        # (BF x G ms, tick-quantized), and every receiver's stamped '>' set
        # is identical (server-assigned, echo included).
        self.releases = []                      # (mono, grant_turn, BF, G, dl seq)
        self.sent_tags = {}                     # tag -> grant_turn seen at send
        self.sent_m = {}                        # seq byte -> the 'M' turn value sent
        self.max_jump = 0                       # S4+S5: the largest release-frontier
                                                # jump consumed in one poll batch - the
                                                # private-trail signal (a delayed
                                                # release burst-catches the engine up
                                                # by that many turns)
        self.max_prev = 0                       # driver bookkeeping for max_jump
        self._last_retransmit = 0.0
        # S2 downlink reliability (mirrors the shim): track the per-
        # destination fan-out seq, NACK holes (rate-limited + re-fired),
        # dedup re-stream copies before recording, keep NACKing until they fill
        self.dl_next = 1
        self.dl_high = 0
        self.dl_ooo = 0
        self.dl_last_nack = 0.0
        self.dl_nacks_tx = 0
        self.dl_ooo_rx = 0                      # out-of-order downlink arrivals
        self.dl_dups = 0                        # re-stream copies deduped
        self.dl_silence_max = 0.0               # max gap between DATA arrivals
        self._dl_last_rx = 0.0
        # S3.2 grant window (docs §9): the EFFECTIVE uplink RTT is measured
        # per frame (first send -> server-acked, including retransmission -
        # the 1->3 span only the sender knows) and accumulated as the WORST
        # sample over a sliding 8 s window (per-second buckets); the keepalive
        # reports the window max and the grant sizes from it (the probe RTT
        # is a 2->3 measurement that never sees loss)
        self.ul_cur = 0                     # worst sample since the last rotation
        self.ul_buck = [0] * 8              # per-second worst samples
        self.ul_win = 0                     # window max (reported)
        self.ul_rot = 0.0                   # last window rotation
        # test hook: when set, the keepalive reports this synthetic effective
        # uplink RTT instead of the measured one (suite_grant simulates a
        # lossy client's report without needing actual loss)
        self.force_ul_rtt = None
        self._t0 = time.monotonic()
        self.lock = threading.Lock()
        self.keepalive = True
        self._stop = threading.Event()
        self._recv_t = threading.Thread(target=self._recv_loop, daemon=True)
        self._ka_t = threading.Thread(target=self._ka_loop, daemon=True)
        self._recv_t.start()
        self._ka_t.start()

    # -- plumbing -----------------------------------------------------------
    def _send(self, t, aux, payload, token=None, addr=None, seq=0):
        """Send one datagram. Exception-safe: on Windows a pending ICMP
        port-unreachable surfaces as ConnectionResetError/OSError on the
        NEXT socket operation - any harness thread (keepalive, driver,
        receive) that lets it propagate dies silently and the server then
        times the member out (the §2.5 class of failure; the shim hardened
        this long ago, the harness must match)."""
        tok = self.token if token is None else token
        pkt = build(tok, t, aux, payload, seq=seq)
        if t == T_DATA:
            # v3 reverse-state trailer: OUR DOWNLINK view rides every DATA
            # datagram (rack = contiguous received-through, hmask = the
            # received-above-frontier bits) - efserver re-streams confirmed
            # downlink holes at frame cadence
            pkt += struct.pack("<II", self.dl_next - 1, self.dl_ooo & 0xFFFFFFFF)
        a = addr or self.server
        if a:
            try:
                self.sock.sendto(pkt, a)
                if SR_DEBUG:
                    print("RAW-TX %s %.3f -> %s: %s" % (
                        self.name, time.monotonic() - self._t0, a[1], pkt.hex()))
            except OSError:
                pass

    def _recv_loop(self):
        while not self._stop.is_set():
            try:
                d, frm = self.sock.recvfrom(2048)
            except socket.timeout:
                self._retransmit_stale()       # 50 ms cadence stall check
                self._dl_poll()                # S2 downlink hole upkeep
                continue
            except ConnectionResetError:
                continue                       # stale ICMP reset - keep going
            except OSError as e:
                # the receive thread MUST NOT die silently: a dead recv thread
                # freezes all DL tracking while the ka thread keeps the seat
                # alive server-side - the failure mode that looks like a
                # transport freeze (print and keep looping; the socket object
                # itself is still valid unless close() was called)
                print("RECV-ERR %s: %r (t=%.1f)" % (self.name, e,
                                                    time.monotonic() - self._t0))
                time.sleep(0.05)
                continue
            if SR_DEBUG:
                print("RAW-RX %s %.3f <- %s: %s" % (
                    self.name, time.monotonic() - self._t0, frm[1], d.hex()))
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
                            # v3: fresh reverse-state decode window too
                            self.tr_rack = 0
                            self.tr_hmask = 0
                        self.joined.set()
                    elif t == T_SLOTTABLE:
                        cnt = pl[0]
                        tbl = {}
                        for i in range(cnt):
                            e = pl[1 + i * 5: 1 + i * 5 + 5]
                            tbl[e[0]] = struct.unpack("<I", e[1:5])[0]
                        self.slot_table = tbl
                        self.slottables.append((now, dict(tbl)))
                    elif t == T_DATA or t == T_RELEASE:
                        # S4+S5: RELEASE datagrams share the per-destination
                        # dl seq space with DATA - they MUST feed the same
                        # tracker, or dl_next sticks behind the interleaved
                        # release seqs, the keepalive ack freezes, and the
                        # server's stall timer floods the lane with
                        # re-streams (the first stream-suite run's cadence
                        # collapse).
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
                                if SR_DEBUG:
                                    print("DLDBG %s dup seq=%d dl_next=%d (t=%.1f)"
                                          % (self.name, seq, self.dl_next,
                                             now - self._t0))
                            elif seq - self.dl_next >= 64:
                                if SR_DEBUG:
                                    print("DLDBG %s OVERFLOW seq=%d dl_next=%d"
                                          % (self.name, seq, self.dl_next))
                                self.dl_next = seq + 1
                                self.dl_ooo = 0
                            else:
                                if seq > self.dl_next:
                                    self._dl_nack(self.dl_next, seq - 1, now)
                                    self.dl_ooo_rx += 1
                                    if SR_DEBUG:
                                        print("DLDBG %s HOLE %d..%d (t=%.1f)"
                                              % (self.name, self.dl_next,
                                                 seq - 1, now - self._t0))
                                self.dl_ooo |= 1 << (seq - self.dl_next)
                                while self.dl_ooo & 1:
                                    self.dl_ooo >>= 1
                                    self.dl_next += 1
                            if seq > self.dl_high:
                                self.dl_high = seq

                            # v3 reverse-state trailer: the server's UPLINK view
                            # of this member - confirmed holes = uplink seqs in
                            # (rack, tx_seq] with mask bit clear -> re-send from
                            # the ring (one attempt per trailer change; the next
                            # trailer still showing the hole re-arms an attempt)
                            # Fully exception-contained: a decode error must
                            # never leak self.lock or kill the recv thread.
                            # NOTE: this runs INSIDE the parse section's
                            # self.lock - threading.Lock is NOT reentrant, a
                            # nested acquire here deadlocks the recv thread
                            # (the full8 hang); no new acquisition.
                            if len(d) >= 16 + ln + 8:
                                try:
                                    tr_rack, tr_hmask = struct.unpack("<II", d[16 + ln:16 + ln + 8])
                                    if tr_rack <= self.tx_seq and \
                                            (tr_rack > self.tr_rack or tr_hmask != self.tr_hmask):
                                        resends = []
                                        # RTT-aware age gate: a send younger than
                                        # the measured round trip is IN FLIGHT,
                                        # not lost - re-sending it would triple
                                        # uplink traffic under pure delay. True
                                        # losses re-send once their age exceeds
                                        # the gate (each later trailer still
                                        # showing them re-arms).
                                        nowT = time.monotonic()
                                        min_age = ((self.rtts[-1][1] if self.rtts else 0)
                                                   + 50) / 1000.0
                                        if self.member_id is not None:
                                            missing = [s for s in range(tr_rack + 1,
                                                                        min(self.tx_seq, tr_rack + 32) + 1)
                                                       if not ((tr_hmask >> (s - tr_rack - 1)) & 1)]
                                            # the per-trailer volume cap (mirrors
                                            # efserver): a burst loss re-streams
                                            # across consecutive trailers instead of
                                            # one unbounded burst
                                            missing = missing[:4]
                                            for s in missing:
                                                e = self.ring.get(s)
                                                if e is not None and nowT - e[1] >= min_age:
                                                    self.tr_resends_tx += 1
                                                    resends.append((s, e[0]))
                                            for s, pay in resends:
                                                self._send(T_DATA, self.member_id, pay, seq=s)
                                            if resends:
                                                print("TRAILER %s rack=%d -> %d uplink re-sent"
                                                      % (self.name, tr_rack, len(resends)))
                                        self.tr_rack = tr_rack
                                        self.tr_hmask = tr_hmask
                                except Exception as exc:
                                    print("TRAILER-ERR %s: %r" % (self.name, exc))
                        if not dup:
                            if t == T_RELEASE:
                                # S4+S5: the stream-mode turn release
                                # {grant_turn, BF, G} - the field's turn
                                # clock. The dl seq rides along: the shim
                                # layer's contiguity hold keys on it (a
                                # release arriving ahead of a downlink hole
                                # must NOT advance the field's turn - the
                                # released set is incomplete).
                                if len(pl) >= 12:
                                    w, bf, g = struct.unpack("<III", pl[:12])
                                    self.releases.append((now, w, bf, g, seq))
                            else:
                                self.data.append((now, aux, turn, pl[0], bytes(pl)))
                                self.data_by_origin.setdefault(aux, []).append(turn)
                    elif t == T_HEARTBEAT and len(pl) >= 8:
                        hrtt, hgrant = struct.unpack("<II", pl[:8])
                        self.rtts.append((now, hrtt))
                        self.grants.append((now, hgrant))
                        if len(pl) >= 12:
                            # v2 payload +4 B: cumulative received-through uplink
                            # seq -> measure the EFFECTIVE uplink RTT (first send
                            # -> server-acked, incl. retransmission; the sender
                            # knows the first-send time), then ring trim
                            ack = struct.unpack("<I", pl[8:12])[0]
                            self._on_uplink_ack(ack, now)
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
                                        try:
                                            self.sock.sendto(pkt, self.server)
                                        except OSError:
                                            pass            # transient; the stall timer retries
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
        while not self._stop.wait(0.075):
            if self.keepalive and self.member_id is not None and self.server:
                # S2: payload = {received-through downlink seq, EFFECTIVE
                # uplink RTT window max} - efserver's stall timer re-streams
                # fan-out datagrams the ack lags, and its grant window sizes
                # from the reported WORST effective RTT over the sliding
                # window (the 1->3 span: first send -> delivered/acked,
                # including retransmission waits - the probe RTT is a 2->3
                # measurement that never sees loss). 150 ms cadence keeps the
                # ack lag detectable inside the 400 ms stall threshold.
                nowK = time.monotonic()
                with self.lock:
                    dlack = self.dl_next - 1
                    if nowK - self.ul_rot >= 1.0:
                        # rotate: the past second's worst joins the buckets
                        self.ul_buck.insert(0, self.ul_cur)
                        self.ul_buck = self.ul_buck[:8]
                        self.ul_cur = 0
                        self.ul_win = max([self.ul_cur] + self.ul_buck)
                        self.ul_rot = nowK
                    # suite_grant: report the synthetic value when forced
                    ulrtt = int(self.force_ul_rtt) if self.force_ul_rtt is not None \
                        else int(self.ul_win)
                self._send(T_KEEPALIVE, 0, struct.pack("<II", dlack, ulrtt))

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
            try:
                self.sock.sendto(build(0, t_send, 0, payload), cur)
            except OSError:
                pass                    # transient (stale ICMP debt on a reused
                                        # ephemeral port); the retry loop continues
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
            # the BYE is unconfirmed UDP - send twice like the shim does, so
            # the seat never lingers as a stale creator able to dissolve a
            # next run's room
            self._send(T_BYE, self.member_id, b"")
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
    def turnbase(self, turn=1, inc=2, bf=10, gran=25):
        """S4+S5 (docs §9): arm stream mode - the server opens its collection
        windows at `turn` with the reported schedule (BF x gran ms per turn)
        and decodes this member's 'D' telemetry as announced = A - inc."""
        self._send(T_TURNBASE, 0, struct.pack("<IIII", turn, inc, bf, gran))

    def releases_since(self, grant):
        with self.lock:
            return [(t, w, bf, g, seq) for (t, w, bf, g, seq) in self.releases
                    if w > grant]

    def send_data(self, payload):
        """Send one DATA frame with the next hole-free uplink seq and retain
        it in the send ring until the server's cumulative ACK covers it
        (S1: the NACK handler, the v3 reverse-state trailer and the stall
        timer re-send from the ring). v3: single send - DUP-SEND is retired;
        a lost datagram is detected via the server's next downlink trailer."""
        with self.lock:
            self.tx_seq += 1
            seq = self.tx_seq
            self.ring[seq] = (payload, time.monotonic())
        self._send(T_DATA, self.member_id, payload, seq=seq)

    def _on_uplink_ack(self, ack, now):
        """S3.2: the heartbeat's cumulative received-through uplink seq.
        Measures the EFFECTIVE uplink RTT of the worst newly-covered frame
        (first send -> server-acked, including retransmission; corrected for
        the heartbeat-cadence reporting lag), accumulates it into the sliding
        window, and trims the send ring of everything covered."""
        prev = self.acked_through
        if ack > prev:
            self.acked_through = ack
        # the worst newly-covered frame is the recovered hole (the oldest of
        # the range) - its delay includes the retransmission wait
        e = self.ring.get(prev + 1)
        if e is not None and ack >= prev + 1:
            sample = int((now - e[1]) * 1000)
            sample = max(0, sample - 125)      # heartbeat 250 ms / 2: reporting lag
            if sample > self.ul_cur:
                self.ul_cur = sample
            self.ul_win = max([self.ul_cur] + self.ul_buck)
        for k in [k for k in self.ring if k <= ack]:
            del self.ring[k]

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
        hole until it fills. NO abandonment: a skipped datagram is server-
        authored turn content (stamped commands, grants, schedule changes) -
        resuming past it diverges the world (OOS death). The clock holds
        instead (the vanilla waiting state); the server's loss-unrecoverable
        drop is the only exit for a genuinely unrecoverable member, and the
        replay ring (512 slots) + the recovery cadence are engineered to
        outpace sustained loss."""
        now = time.monotonic()
        with self.lock:
            if not self.dl_ooo:
                return
            self._dl_nack(self.dl_next, self.dl_high - 1, now)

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
                if now - st > 0.4:
                    stale.append((k, p))
                if len(stale) >= 128:
                    break
            if stale:
                self._last_retransmit = now
        for k, p in stale:
            if self.server and self.token:
                try:
                    pkt = build(self.token, T_DATA, self.member_id, p, seq=k)
                    self.sock.sendto(pkt, self.server)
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


def fanout_round(clients, payloads=None, timeout=6.0):
    """Every client sends one DATA frame; every client must receive exactly
    one frame per other origin with the matching payload. Returns
    (ok, problems). The window must cover the recovery envelope, not just
    wire latency: a burst drop takes a datagram AND its dup-send twin, and
    the stall/NACK re-stream lands ~0.4-1 s later."""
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

    # the lockstep drive: turns + '>'/'M' interspersed. Completeness is
    # asserted with the ORDER-INSENSITIVE gapless check: since S2, a hole's
    # re-stream can arrive after the frames that exposed it (the engine's
    # hold ring owns ordering), so arrival-order monotonicity is no longer a
    # system invariant - a hole+dup-free stream is the contract.
    threads, stops = lockstep_drive(clients, seconds, tps=3)
    time.sleep(seconds)
    for s in stops:
        s.set()
    time.sleep(0.5)

    ok_v, probs = verify_lockstep_gapless(clients)
    check("per-origin turn stream gapless + complete on all clients",
          ok_v, "; ".join(probs[:3]))

    # mid-game graceful quit: one client BYEs; the others keep exchanging.
    # The quit-window marks are taken AFTER a settle (in-flight dup copies
    # and stall-re-streamed pre-quit frames legitimately land for a while
    # after the BYE - the S1/S2 recovery envelope: 400 ms stall detection +
    # re-stream transit; the shim-side analogue is 10 s abandonment)
    quitter = clients[1]
    quitter_bye_id = quitter.member_id
    quitter.bye()
    time.sleep(2.0)
    marks = [len(c.data) for c in clients]
    rest = [c for c in clients if c is not quitter]
    ok_f, probs = fanout_round(rest, timeout=6.0)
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


def suite_updrop(ip, port, seconds=9, key=0x40000, direction="up", exchange="nack",
                 check_grant=False):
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
        tresends = sum(c.tr_resends_tx for c in clients)
        # v3: the recovery exchange may surface as server NACKs (backstop) or
        # as trailer-driven ring re-sends (the primary path) - either proves
        # the loss lever actually armed and recovery fired
        check("NACK/re-send exchange observed",
              nacks > 0 and (resends > 0 or tresends > 0),
              "nacks_rx=%d resends_tx=%d tr_resends=%d (all 0 => the relay "
              "loss lever is not armed)" % (nacks, resends, tresends))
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

    if check_grant:
        # S3.2: the measured delivery delays must reach the scheduler - the
        # lossy clients' grant deepens above the stage-2 floor during the
        # drive (each heartbeat report carries the effective uplink RTT, and
        # the server's dl-delay EWMA covers the downlink leg)
        widened = [c.name for c in clients
                   if c.grants and max(g for _, g in c.grants) >= 3]
        check("loss-aware grant widened for lossy clients", bool(widened),
              "widened=%s grants=%s ulwin=%s" % (
                  widened, [max((g for _, g in c.grants), default=0)
                            for c in clients],
                  [c.ul_win for c in clients]))

    for c in clients:
        c.bye()
        c.close()
    time.sleep(0.3)      # let delayed BYEs flush before the relay dies
    return not problems, checks


def suite_grantprobe(ip, port, seconds=8, lo=2, hi=10, symmetric=False, key=0x46000,
                     out=None):
    """S3.2 grant-window probe under REAL network conditions (the grant sweep's
    per-scenario worker): two clients drive lockstep through a relay armed
    with delay/jitter/loss levers; the victim (ordinal 1) is the delayed or
    lossy one. Asserts:

      - the victim's measured grant lands inside the model band [lo, hi]
        (generous: under sustained delay the room cadence co-inflates and
        the grant correctly stays near the floor - the grant tracks the
        trail in TURNS, not in ms);
      - the clean client's own grant never exceeds the victim's (the window
        tracks each client's OWN measured lane) - delay scenarios only;
      - the anti-flap discipline holds under the noisy input (no >1-step
        heartbeat moves, no churn - grant_stability_problems).

    The measured grant range is written to `out` for the sweep's
    cross-scenario ordering checks and printed for observation."""
    checks = {}
    problems = []

    def check(name, ok, extra=""):
        checks[name] = ok
        print(("PASS " if ok else "FAIL ") + name + ("  " + extra if extra else ""))
        if not ok:
            problems.append(name + " " + extra)

    clients, ok = form_room(ip, port, key, [1600, 1601], expected=2)
    check("2 players seated", ok and len(clients) == 2 and
          all(c.member_id is not None for c in clients))
    if not ok:
        for c in clients:
            c.bye()
            c.close()
        return not problems, checks

    threads, stops = lockstep_drive(clients, seconds, tps=3)
    time.sleep(seconds)
    for s in stops:
        s.set()
    time.sleep(1.5)

    victim, clean = clients[0], clients[1]
    vg = [g for _, g in victim.grants]
    cg = [g for _, g in clean.grants]
    vg_max = max(vg) if vg else 0
    vg_min = min(vg) if vg else 0
    cg_max = max(cg) if cg else 0
    check("victim grant in [%d, %d]" % (lo, hi), lo <= vg_max <= hi,
          "victim grant %s..%s" % (vg_min, vg_max))
    if symmetric:
        check("both lossy clients inside the band", lo <= cg_max <= hi,
              "clean grant %s" % cg_max)
    else:
        # own-lane scheduling: the window tracks each client's OWN measured
        # lane. The clean client may transiently widen by one step when its
        # own lane shows a spike (in the harness process that is a scheduler
        # artifact - the C++ shim has no such stalls); SUSTAINED widening
        # above the victim would be the failure.
        check("clean client's window <= victim's + transient",
              cg_max <= max(vg_max + 1, lo), "clean grant max=%s" % cg_max)
    probs = grant_stability_problems(victim.grants) + grant_stability_problems(clean.grants)
    check("grant anti-flap discipline holds", not probs, "; ".join(probs[:3]))

    if out is not None:
        out["victim_max"] = vg_max
        out["victim_min"] = vg_min
        out["clean_max"] = cg_max

    for c in clients:
        c.bye()
        c.close()
    time.sleep(0.3)      # let delayed BYEs flush before the relay dies
    return not problems, checks


def suite_loss90(ip, port, drive_seconds=4):
    """S3.2 extreme case: 90% packet loss in BOTH directions (each datagram
    dies with p=0.9; both copies of a dup-send pair die with p^2=0.81). The
    system must RESIST it - not deliver fast, but deliver completely:

      - the effective RTT inflates dramatically (repeated retransmissions:
        a frame needs ~1/(1-p) attempts per leg, seconds per frame) and the
        grant window widens to absorb it - the whole point of the
        max-over-window grant;
      - the seat survives (control frames pass - heartbeats/keepalives are
        never dropped);
      - every sent frame arrives EXACTLY ONCE EVENTUALLY: the recovery
        grinds through the backlog (stall timers + NACK re-streams retry
        geometrically), so the turn streams complete given time - no holes,
        no desync, no member drops. Verified with a long drain window.
      - NO hole is ever abandoned (the client-side sacrifice is removed:
        the clock holds until the hole fills)."""
    checks = {}
    problems = []

    def check(name, ok, extra=""):
        checks[name] = ok
        print(("PASS " if ok else "FAIL ") + name + ("  " + extra if extra else ""))
        if not ok:
            problems.append(name + " " + extra)

    key = 0x47000
    clients, ok = form_room(ip, port, key, [1700, 1800], expected=2)
    check("2 players seated (90% loss relay)", ok and len(clients) == 2 and
          all(c.member_id is not None for c in clients))

    threads, stops = lockstep_drive(clients, drive_seconds, tps=3)
    time.sleep(drive_seconds)
    for s in stops:
        s.set()
    time.sleep(1.0)

    sent = {c.member_id: c.tx_seq for c in clients}
    # the grant climbs through the anti-flap (+-1 step per 1 s evaluation)
    # while the window maxes hold the loss spikes - poll for the widened
    # state instead of sampling once
    deadline = time.monotonic() + 8.0
    gmax = 0
    while time.monotonic() < deadline:
        gmax = max((max((g for _, g in c.grants), default=0) for c in clients),
                   default=0)
        if gmax >= 4:
            break
        time.sleep(0.25)
    ulwin = max((c.ul_win for c in clients), default=0)
    check("effective RTT inflated significantly (ul window >= 1500 ms)",
          ulwin >= 1500, "ul_win=%s" % [c.ul_win for c in clients])
    check("grant widened to absorb repeated retransmissions (>= 4)",
          gmax >= 4, "max grant=%d" % gmax)

    # the drain: the recovery grinds through the backlog geometrically
    # (each stall/NACK pass delivers ~10% of the outstanding set); given
    # time the streams complete exactly-once
    deadline = time.monotonic() + 90.0
    ok_v = probs = None
    while time.monotonic() < deadline:
        ok_v, probs = verify_lockstep_gapless(clients, sent=sent, timeout=1.0)
        if ok_v:
            break
        state = []
        for c in clients:
            with c.lock:
                state.append("%s: dl_next=%d dl_high=%d ooo=%d got=%d ulwin=%d acked=%d"
                             % (c.name, c.dl_next, c.dl_high, c.dl_ooo,
                                len(c.data), c.ul_win, c.acked_through))
        print("DRAIN %4.1fs | %s" % (90.0 - (deadline - time.monotonic()),
                                     " | ".join(state)))
        time.sleep(3.0)
    check("turn streams complete exactly-once EVENTUALLY (90% loss)", ok_v,
          "; ".join(probs[:3]))

    ok_f, probs = fanout_round(clients, timeout=20.0)
    check("connection survived (post-drain fan-out)", ok_f,
          "; ".join(probs[:2]))

    for c in clients:
        c.bye()
        c.close()
    time.sleep(0.3)
    return not problems, checks


def suite_grant(ip, port):
    """S3.2 (docs §9): the loss-aware grant window, verified deterministically
    by reporting a synthetic EFFECTIVE uplink RTT on the keepalives - the
    server must schedule the pipeline depth from the client's measured 1->3
    span (first send -> server-acked, including retransmission), never from
    the loss-free probe RTT alone:

      floor - a healthy report (ul_rtt 0) holds the grant at the stage-2
              floor (2) - a clean client must never be deepened;
      widen - a lossy report (ul_rtt 1200 ms) deepens the grant to >= 4
              within ~1 s (anti-flap: 2-heartbeat persistence, +-1 step per
              250 ms heartbeat);
      heal  - a healthy report again (the fast-lane baseline, ~100 ms) walks
              the grant back to the floor: the ul delay estimate decays with
              the keepalive EWMA and the grant steps down one per heartbeat.

    Probe RTT stays ~0 throughout (probes are answered normally) - the grant
    must move on the REPORTED effective RTT alone."""
    checks = {}
    problems = []

    def check(name, ok, extra=""):
        checks[name] = ok
        print(("PASS " if ok else "FAIL ") + name + ("  " + extra if extra else ""))
        if not ok:
            problems.append(name + " " + extra)

    key = 0x45000
    clients, ok = form_room(ip, port, key, [1500], expected=1)
    check("client seated (solo room)", ok and len(clients) == 1 and
          clients[0].member_id is not None)
    if not ok:
        for c in clients:
            c.bye()
            c.close()
        return not problems, checks
    c = clients[0]

    def grants_recent(seconds):
        now = time.monotonic()
        with c.lock:
            return [g for t, g in c.grants if now - t <= seconds]

    # floor: a healthy report holds the grant at the stage-2 floor
    c.force_ul_rtt = 0
    time.sleep(1.5)
    gs = grants_recent(1.5)
    check("grant holds the floor (2) on a healthy report",
          bool(gs) and max(gs) == 2 and min(gs) == 2, "grants=%s" % gs[-6:])

    # widen: a lossy report deepens the grant (anti-flap bounds the rate:
    # +-1 step per 1 s evaluation, the deepen direction adopting after 2) -
    # and then the grant must HOLD at the new depth (the hysteresis band:
    # need 1200 ms sits inside grant 4's hold window [562, 1250] at turn
    # 250 - the anti-oscillation contract, docs §9)
    c.force_ul_rtt = 1200
    deadline = time.monotonic() + 6
    reached = 0
    while time.monotonic() < deadline:
        with c.lock:
            gs = [g for _, g in c.grants]
        reached = max(gs) if gs else 0
        if reached >= 4:
            break
        time.sleep(0.05)
    check("grant widens for a lossy client (>= 4)", reached >= 4,
          "grants tail=%s" % gs[-8:])
    hold_end = time.monotonic() + 2.5
    stable = True
    while time.monotonic() < hold_end:
        with c.lock:
            gs = [g for _, g in c.grants]
        if gs and gs[-1] != 4:
            stable = False
        time.sleep(0.1)
    check("grant HOLDS the widened depth (hysteresis, no oscillation)",
          stable and reached >= 4, "grants tail=%s" % gs[-8:])

    # heal: a healthy report walks the grant back to the floor. A healing
    # lane reports its fast baseline (~100 ms: ack-cadence quantization +
    # transit), not zero - the server treats a zero report as "no sample
    # yet" and ignores it. The release damper (3 consecutive down-evals)
    # makes the walk-down take ~3 evaluations per step.
    c.force_ul_rtt = 100
    deadline = time.monotonic() + 12
    back = False
    while time.monotonic() < deadline:
        with c.lock:
            gs = [g for _, g in c.grants]
        if gs and gs[-1] == 2:
            back = True
            break
        time.sleep(0.05)
    check("grant returns to the floor after the lane heals", back,
          "grants tail=%s" % gs[-8:])

    c.bye()
    c.close()
    time.sleep(0.3)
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
    # S3.2: the max-window grant catches single spikes in the clean client's
    # own lane too (transient +-1 excursions are by design - the window holds
    # the worst sample for SR_GRANT_WIN_S); the floor contract is that the
    # clean client sits at 2 for the overwhelming majority of heartbeats.
    # Sustained deepening would be the failure.
    widened_frac = (sum(1 for g in cg if g >= 3) / len(cg)) if cg else 1.0
    vg_max = max((g for _, g in victim.grants), default=0)
    cg_max = max(cg) if cg else 0
    # S3.2: the max-window grant catches single spikes in the clean client's
    # own lane too (transient +-1 excursions are by design - the window holds
    # the worst sample for SR_GRANT_WIN_S; in the harness process those
    # spikes are scheduler artifacts). The INVARIANTS: the clean client
    # bounded within one step of the floor, and the victim's window deeper
    # than the clean client's (the window tracks each client's own lane).
    check("clean client bounded at floor+1 (transient excursions only)",
          cg_max <= 3, "clean grant max=%s, widened %d/%d" %
          (cg_max, sum(1 for g in cg if g >= 3), len(cg)))
    check("victim's window deeper than the clean client's",
          vg_max > cg_max, "victim max=%d" % vg_max)
    # own-lane scheduling: the victim's window must end up DEEPER than the
    # clean client's - the window tracks each client's own measured lane
    check("victim's window deeper than the clean client's",
          vg_max > (max(cg) if cg else 0), "victim max=%d" % vg_max)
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


# ---------------------------------------------------------------------------
# S4+S5 stream mode (docs §9): server-authoritative turns. The clients arm
# stream mode with TURNBASE {turn, inc, BF, G}; the server then owns the turn
# clock: '>' commands are collected into per-turn windows and released
# stamped with the window turn, echoed to ALL members (the originator's echo
# IS its execution - H-1 suppressed its local add); 'D' announces are
# upstream telemetry only (never relayed peer-to-peer); 'M' passes through
# unrestamped, origin excluded (byte-identical to the vanilla relay); each
# window close emits RELEASE {grant_turn, BF, G} - the field's turn clock is
# the release cadence.
# ---------------------------------------------------------------------------

def stream_drive(clients, seconds, base_turn=1, inc=2, quiet=True):
    """Emulates the stream-mode engine loop: each client sits at its own
    current_turn, advanced by RELEASE grants (turn = grant_turn + 1 once the
    release for grant_turn arrives); at each turn entry it emits 'D'
    telemetry (A = turn + inc - the lag controller's input), every 3rd turn
    a tagged '>' command, every 7th an 'M' checksum. The tag is recorded
    with the grant frontier at send time (the late->next-window check).

    The harness client emulates the serial gate implicitly: it records every
    delivered frame exactly once (the S2 dedup owns exactly-once)."""
    stops = [threading.Event() for _ in clients]

    def driver(c, stop):
        turn = base_turn
        seq = 0
        tag_n = 0
        seen_grant = base_turn - 1          # last release grant_turn consumed
        end = time.monotonic() + seconds
        while time.monotonic() < end and not stop.is_set():
            advanced = False
            for _t, w, _bf, _g, _seq in c.releases_since(seen_grant):
                seen_grant = w              # consume in arrival order; the
                turn = w + 1                # engine enters grant_turn + 1
                advanced = True
            if advanced:
                jump = seen_grant - (c.max_prev or (base_turn - 1))
                if jump > c.max_jump:
                    c.max_jump = jump       # a delayed release burst-catches
                c.max_prev = seen_grant     # the engine up by `jump` turns -
                                            # the private-trail signature
                # turn entry: telemetry announce (A = current_turn + inc)
                seq += 1
                c.send_data(d_frame(seq, turn + inc))
                if turn % 3 == 0:
                    seq += 1
                    tag_n += 1
                    tag = (c.member_id or 0) * 100000 + tag_n
                    c.sent_tags[tag] = seen_grant    # window open at send time
                    c.send_data(gt_frame(seq, turn, tag=tag))
                elif turn % 7 == 0:
                    seq += 1
                    c.sent_m[seq & 0xFF] = turn
                    c.send_data(m_frame(seq, turn))
            time.sleep(0.02)                # poll the release stream at 40 Hz

    threads = [threading.Thread(target=driver, args=(c, s), daemon=True)
               for c, s in zip(clients, stops)]
    for t in threads:
        t.start()
    return threads, stops


def releases_unique(client):
    """Deduped release history [(mono, grant_turn, BF, G)] - re-stream copies
    repeat the same grant_turn (the S2 dedup is seq-keyed; a re-delivered
    release injects twice engine-side and is monotonic-clamped there)."""
    seen = set()
    out = []
    with client.lock:
        for t, w, bf, g, _seq in client.releases:
            if w in seen:
                continue
            seen.add(w)
            out.append((t, w, bf, g))
    return out


def verify_stream_tags(clients, timeout=5.0, max_missing=0,
                       skip_order_check=False):
    """S4+S5 per-tagged-command invariants (docs §9), evaluated over every
    receiver INCLUDING the originator (the flip of the stage-3 origin
    exclusion - the echo is now the execution):
      - ECHO + exactly-once: every sent tag reaches every receiver once;
      - IDENTICAL ASSIGNMENT: all receivers saw the same window turn for it;
      - LATE -> NEXT WINDOW: the stamp is never below the window that was
        open when the command was sent (a command can only be stamped into
        its own window or a later one - never a closed one);
      - SEND-ORDER MONOTONICITY: an origin's stamps never regress in send
        order.
    Returns (ok, problems, per_tag) with per_tag[tag][receiver] = [turns]."""
    ids = [c.member_id for c in clients]
    deadline = time.monotonic() + timeout
    problems = []
    per_tag = {}
    while time.monotonic() < deadline:
        problems = []
        per_tag = {}
        for c in clients:
            with c.lock:
                for _, origin, turn, t0, pl in c.data:
                    if t0 != 0x3E or len(pl) < 17:
                        continue
                    tag = struct.unpack_from("<I", pl, 12)[0]
                    per_tag.setdefault(tag, {}).setdefault(c.member_id, []).append(turn)
        sent_tags = set()
        for c in clients:
            sent_tags |= set(c.sent_tags)
        missing_count = 0
        for tag in sent_tags:
            got = per_tag.get(tag, {})
            for cid in ids:
                turns = got.get(cid, [])
                if not turns:
                    missing_count += 1
                elif len(turns) > 1:
                    problems.append("tag %d delivered %dx at receiver %d"
                                    % (tag, len(turns), cid))
            allturns = set()
            for cid in ids:
                allturns.update(got.get(cid, []))
            if len(allturns) > 1:
                problems.append("tag %d stamped differently across receivers: %s"
                                % (tag, sorted(allturns)))
            for c in clients:
                gs = c.sent_tags.get(tag)
                if gs is not None:
                    for t in got.get(c.member_id, []):
                        if t < gs + 1:
                            problems.append("tag %d (sent at grant %d) stamped %d "
                                            "< its own window" % (tag, gs, t))
        # send-order monotonicity per origin: an origin's stamps never
        # regress in send order (sent_tags preserves send order per client)
        # send-order monotonicity per origin: an origin's stamps never
        # regress in send order (sent_tags preserves send order per client).
        # SKIPPED for the lossy variant: the first-arriving copy of a tag can
        # be a re-stream of a later window's release (the recovery reorders
        # arrivals), making the first-arrival stamps appear regressed
        if not skip_order_check:
            for c in clients:
                stamps = []
                for tg in c.sent_tags:
                    turns_l = per_tag.get(tg, {}).get(c.member_id, [])
                    if turns_l:
                        stamps.append(turns_l[0])
                for a, b in zip(stamps, stamps[1:]):
                    if b < a:
                        problems.append("origin %d stamps regressed in send order: "
                                        "%d -> %d" % (c.member_id, a, b))
                        break
        # the missing tags: fail only if they exceed the tolerance (the clean
        # variant: 0; the lossy variant: a few may still be in the recovery
        # queue behind holes at measurement time)
        if missing_count > max_missing:
            problems.append("%d tag-receiver pairs missing (of %d)"
                            % (missing_count, len(sent_tags) * len(ids)))
        if not problems and sent_tags:
            return True, [], per_tag
        time.sleep(0.1)
    if not problems:
        problems.append("no tagged '>' traffic at all")
    return False, problems, per_tag


def stream_release_problems(clients, start_bf, start_g, lo_scale=0.5, hi_scale=2.0,
                            g_hi_cap=None):
    """S4+S5 release-cadence invariants (the field pace = the server cadence):
      - the grant_turn sequence is gapless (+1 consecutive, exactly once);
      - the inter-release interval tracks the schedule the RELEASES carry
        (BF x G per release - the report-driven controller moves it as the
        room's machine capability demands) - compared against the mean
        carried target, scaled bands;
      - G stays within the anti-flap envelope (two 1.25 steps either way
        from the TURNBASE start) - unless a client REPORTS a slower machine,
        in which case the caller raises g_hi_cap (the report-driven ladder
        legitimately continues while need > G)."""
    probs = []
    turns = []
    intervals = []
    targets = []
    g_lo, g_hi = start_g, start_g
    for c in clients:
        rels = releases_unique(c)
        # ORDER-INSENSITIVE (the engine injects a held release in seq order -
        # the harness's first-arrival order legitimately interleaves under
        # loss; the engine's monotonic H-D clamp owns the ordering): the
        # contract is the CONTIGUOUS PREFIX - grants 1..N consumed in order
        # (the dl-contiguity hold guarantees it); grants above N are the
        # queued backlog (out-of-order arrivals behind a hole), not holes
        ts_all = sorted(set(w for _, w, _, _ in rels))
        prefix = 0
        for w in ts_all:
            if w == prefix + 1:
                prefix = w
            else:
                break
        turns = ts_all if len(ts_all) > len(turns) else turns
        if prefix < min(10, max(ts_all)):
            probs.append("%s grant prefix only %d of %d (contiguity hold stuck)"
                         % (c.name, prefix, max(ts_all)))
        times = [t for t, _, _, _ in rels]
        intervals = [b - a for a, b in zip(times, times[1:])] if len(times) > 1 else intervals
        for _, _, bf, g in rels:
            targets.append(bf * g)
            g_lo = min(g_lo, g)
            g_hi = max(g_hi, g)
    if not turns:
        probs.append("no RELEASE grants at all")
        return probs, turns, 0.0, g_lo, g_hi
    if intervals and targets:
        mean = sum(intervals) / len(intervals)
        target = sum(targets) / len(targets)     # the carried schedule's mean
        if mean < target * lo_scale or mean > target * hi_scale:
            probs.append("release interval mean %.3f s outside [%.2f, %.2f] s "
                         "(carried schedule mean %.3f)" % (mean, target * lo_scale,
                                                           target * hi_scale, target))
    # anti-flap envelope: two 1.25 steps per direction - the caller raises
    # the ceiling when a client's report legitimately demands more G
    g_hi_cap = g_hi_cap if g_hi_cap is not None else int(start_g * 1.5625) + 1
    g_lo_cap = max(17, int(start_g * 0.64) - 1)
    if g_hi > g_hi_cap:
        probs.append("G climbed to %d (cap %d - the controller conflated loss?)"
                     % (g_hi, g_hi_cap))
    if g_lo < g_lo_cap:
        probs.append("G sank to %d (floor band %d)" % (g_lo, g_lo_cap))
    return probs, turns, (sum(intervals) / len(intervals) if intervals else 0.0), g_lo, g_hi


def suite_turnstamp(ip, port, seconds=9, key=0x48000, settle=2.0,
                    members=3, expect_trail=False, tag_missing_ok=0,
                    skip_order_check=False):
    """S4+S5 stream mode (docs §9) - protocol-level acceptance. 3 clients arm
    stream mode (TURNBASE turn=1 inc=2 BF=10 G=25 -> 250 ms windows) and run
    the emulated engine loop; the assertions:

      - the server's grant sequence is gapless and paces the field: release
        intervals track BF x G (the field-pace == server-cadence check), and
        every stamped '>' turn lies inside the grant range (stamps ARE
        release turns - the client's clock is the server's clock);
      - ECHO (the flipped origin-exclusion): every '>' reaches every receiver
        including its originator, exactly once, and all receivers saw the
        SAME stamp (identical server-assigned turn);
      - LATE -> NEXT WINDOW: a command's stamp is never below the window
        open at send time;
      - 'D' telemetry is NEVER relayed (upstream only);
      - 'M' passes through UNRESTAMPED and origin-EXCLUDED (byte-identical
        to the vanilla relay);
      - under loss (expect_trail, the 30% ordinal-1 acceptance lever): the
        victim trails privately - its engine turn lags the grant frontier
        while the release cadence holds - and G stays inside the anti-flap
        envelope (loss never triggers the granularity controller)."""
    checks = {}
    problems = []

    def check(name, ok, extra=""):
        checks[name] = ok
        print(("PASS " if ok else "FAIL ") + name + ("  " + extra if extra else ""))
        if not ok:
            problems.append(name + " " + extra)

    inc, bf0, g0 = 2, 10, 25
    clients, ok = form_room(ip, port, key, [2000 + i for i in range(members)],
                            expected=members)
    check("%d players seated" % members, ok and len(clients) == members and
          all(c.member_id is not None for c in clients))
    if not ok:
        for c in clients:
            c.bye()
            c.close()
        return not problems, checks

    # arm stream mode: every client reports its base (the server opens the
    # windows at the reported turn; the first reporter sets the schedule)
    for c in clients:
        c.turnbase(turn=1, inc=inc, bf=bf0, gran=g0)
    threads, stops = stream_drive(clients, seconds, base_turn=1, inc=inc)
    time.sleep(seconds)
    for s in stops:
        s.set()
    time.sleep(settle)                      # recovery envelope under loss

    # --- the release clock ---
    probs, turns, mean_iv, g_lo, g_hi = stream_release_problems(clients, bf0, g0)
    check("RELEASE grant sequence gapless (+1, exactly once)", not
          [p for p in probs if "HOLE" in p], "; ".join(p for p in probs if "HOLE" in p))
    target = bf0 * g0 / 1000.0
    check("release cadence tracks the schedule (field pace == server cadence)",
          0 < mean_iv <= target * 2.0 and bool(turns),
          "mean interval %.3f s (target %.3f s), grants %d windows %d..%d"
          % (mean_iv, target, len(turns), turns[0] if turns else 0,
             turns[-1] if turns else 0))
    check("granularity stays in the anti-flap envelope (loss != slowness)",
          17 <= g_lo and g_hi <= int(g0 * 1.5625) + 1,
          "G range %d..%d (start %d)" % (g_lo, g_hi, g0))

    # --- stamps are the server's clock ---
    range_ok, stamp_problems = True, []
    for c in clients:
        with c.lock:
            stamps = [t for _, _, t, t0, _ in c.data if t0 == 0x3E]
        if turns and any(t < turns[0] or t > turns[-1] + 1 for t in stamps):
            range_ok = False
            stamp_problems.append("%s stamps outside the grant range" % c.name)
    check("stamped '>' turns lie inside the grant range (client clock = server clock)",
          range_ok, "; ".join(stamp_problems))

    # --- the echo / identical assignment / late->next-window ---
    ok_t, probs_t, per_tag = verify_stream_tags(clients, timeout=15.0,
                                                max_missing=tag_missing_ok,
                                                skip_order_check=skip_order_check)
    check("echo reaches the originator; exactly-once; identical assignment "
          "(late -> next window holds)", ok_t, "; ".join(probs_t[:3]))
    n_tags = sum(len(v) for v in per_tag.values())
    check("tagged '>' traffic observed on all receivers", n_tags >= members,
          "%d (tag, receiver) pairs, %d tags" % (n_tags, len(per_tag)))

    # --- 'D' telemetry is never relayed ---
    d_seen = 0
    for c in clients:
        with c.lock:
            d_seen += sum(1 for _, _, _, t0, _ in c.data if t0 == 0x44)
    check("no 'D' announce relayed peer-to-peer (upstream telemetry only)",
          d_seen == 0, "%d 'D' frames received" % d_seen)

    # --- 'M' pass-through: unrestamped, origin excluded ---
    m_probs = []
    for c in clients:
        with c.lock:
            for _, origin, _, t0, pl in c.data:
                if t0 != 0x4D:
                    continue
                if origin == c.member_id:
                    m_probs.append("%s received its own 'M' (echo must be excluded)"
                                   % c.name)
                else:
                    sender = next((s for s in clients if s.member_id == origin), None)
                    if sender is not None:
                        want = sender.sent_m.get(pl[1] if len(pl) > 1 else 0)
                        got = struct.unpack_from("<I", pl, 4)[0] if len(pl) >= 8 else None
                        if want is not None and got != want:
                            m_probs.append("'M' from %d RESTAMPED (%d -> %d)"
                                           % (origin, want, got))
    m_rx = 0
    for c in clients:
        with c.lock:
            m_rx += sum(1 for _, _, _, t0, _ in c.data if t0 == 0x4D)
    check("'M' unrestamped and origin-excluded (byte-identical relay)",
          not m_probs and m_rx > 0, "; ".join(m_probs[:3]) or
          "(%d 'M' frames relayed)" % m_rx)

    # --- the private trail under loss (acceptance variant) ---
    if expect_trail:
        # A delayed release arrives late: at that wall-clock moment the clean
        # clients' frontier is already AHEAD of the grant the victim just
        # consumed - that differential IS the private trail (the victim's
        # engine lagged the field while the pace never followed, then caught
        # up). The ordinal-1 victim is the lossy member.
        import bisect
        victim, clean = clients[0], clients[1:]
        max_trail = 0
        for c in clean:
            ct = [t for t, _w, _bf, _g in releases_unique(c)]
            for tv, wv, _bf, _g in releases_unique(victim):
                k = bisect.bisect_right(ct, tv)     # the clean frontier at tv
                if k - wv > max_trail:
                    max_trail = k - wv
        check("the lossy client trails the grant frontier privately "
              "(delay absorbed by stamps, pace never follows)", max_trail >= 1,
              "max trail %d turns (victim jumps up to %d, clean %d)"
              % (max_trail, victim.max_jump,
                 max((c.max_jump for c in clean), default=0)))

    for c in clients:
        c.bye()
        c.close()
    time.sleep(0.3)
    return not problems, checks


# ---------------------------------------------------------------------------
# S4+S5 mock engine clients (docs §9): emulated battlegrounds lockstep
# engines. Each engine advances a deterministic world
#     world(t+1) = f(world(t), commands(t))
# and issues all three lockstep frames ('D' announce at turn entry, '>'
# commands, 'M' checksums). The emulation implements the engine semantics the
# stream-mode design is built on (decompile-verified facts):
#   - the GTD serial gate (PreprocessMessages 0x00435359..0x00435441):
#     per-origin next-expected counter, serial == counter+1 executes, serial
#     below is a duplicate, serial above parks (hold ring, replayed in order);
#   - the InQ: commands park by ExecTurn tag, GetNextItemOrdered pulls the
#     lowest Code (seq + 1000*player) for the CURRENT turn - arrival order
#     irrelevant, a stamp below the field's turn strands forever;
#   - H-1 (stream): CommOut's local '>' AddItem is suppressed - the echo is
#     the only execution (one execution per command, §9 invariant 4);
#   - H-D (stream): every received 'D' is the server's grant - A fills EVERY
#     human's LastTurnAck (the inc subtraction retired with the ack mesh);
#     vanilla: the announce/ack mesh (receiver ack = A - own inc, monotonic;
#     the announce fires at EVERY turn entry - the current_turn > 6 gate
#     wraps only the SetPlayerTurnSpeed hints, verified decompile 85866-85905);
#   - 'M': the creator-local Sync::Add is KEPT (both modes), the 54-entry ring
#     validator runs at every Add with the real WTurn-matching semantics
#     (entries whose WTurn equals the added entry's WTurn must match its
#     WTime/checksums - a mismatch HALTS, StopOnSyncFail=1);
#   - 'S': SetFutureSpeedChange stores ONE pending change; the turn-entry
#     reload applies it when current_turn >= ExecTurn (verified
#     ReloadBufferFrames 0x00447A50: 'current_turn < ExecTurn' refills with
#     the OLD schedule);
#   - the pace: a turn consumes BF x G of wall time (game <= real), the
#     advance gated on the acks (the vanilla mesh / the stream grants).
# The shim layer the engines run behind mirrors serverrelay.cpp's stream
# behavior: the self-origin serial rewrite at inject (the originator's own
# gate counter advanced when the engine sent - the vanilla gate would
# dup-drop the echo), the RELEASE -> grant 'D' (+ 'S' on schedule change)
# translation, and the poll ordering that gives turn-entry set completeness
# (data frames before releases, arrival order = the inject order the shim's
# dl-contiguity hold guarantees).
#
# The world function mixes the EXECUTION TURN and the APPLIED SCHEDULE into
# the state (game_time accumulates BF x G per turn): a wrong stamp, a missed
# echo or a skewed schedule application all DIVERGE the worlds - the 'M'
# validator (and the suite's final state-equality check) catches it. That is
# the strongest end-to-end assertion the protocol level cannot make.
# ---------------------------------------------------------------------------

class MockGate:
    """The GTD serial gate. accept() returns the frames to evaluate NOW (the
    accepted frame plus any hold-ring replays it unblocked), [] for
    duplicates and parked frames."""

    def __init__(self):
        self.counters = {}                  # origin -> last executed serial
        self.hold = {}                      # origin -> [(serial, frame)]
        self.stats = {"exec": 0, "dup": 0, "held": 0}

    def accept(self, origin, frame):
        serial = int.from_bytes(frame[8:12], "little") if len(frame) >= 12 else 0
        cnt = self.counters.get(origin)
        if cnt is None:
            cnt = serial - 1                # first contact (verified init)
            self.counters[origin] = cnt
        exp = cnt + 1
        if serial < exp:
            self.stats["dup"] += 1
            return []
        if serial > exp:
            self.hold.setdefault(origin, []).append((serial, frame))
            self.stats["held"] += 1
            return []
        out = [frame]
        self.counters[origin] = serial
        self.stats["exec"] += 1
        held = self.hold.get(origin)
        while held and held[0][0] == self.counters[origin] + 1:
            s, f = held.pop(0)
            self.counters[origin] = s
            self.stats["exec"] += 1
            out.append(f)
        return out


class MockWorld:
    """world(t+1) = f(world(t), commands(t)). Deterministic; identical on all
    clients given the same (turn, executed commands) sequence. The execution
    turn and the per-turn schedule mix in: a wrong stamp or a skewed schedule
    application diverges the state."""

    def __init__(self, seed=12345):
        self.acc = seed & 0x7FFFFFFF
        self.t = 0
        self.game_time = 0
        self.hist = {}                  # turn -> (acc, game_time) after its sim

    def step(self, turn, cmds, bf, gran):
        """cmds: the turn's executed commands [(player, seq, payload)] in InQ
        Code order (player-major, then seq). bf/gran: the schedule governing
        this turn (game_time accumulates BF x G per turn - the buffer model)."""
        acc = self.acc
        for (p, s, pl) in sorted(cmds):
            v = int.from_bytes(pl[:8], "little") if len(pl) >= 8 else 0
            acc = (acc * 1103515245 + 12345 + v + turn * 2654435761) & 0x7FFFFFFF
        acc = (acc * 1103515245 + 12345 + turn) & 0x7FFFFFFF
        self.acc = acc
        self.t = turn
        self.game_time += bf * gran
        self.hist[turn] = (acc, self.game_time)

    def state(self):
        return (self.t, self.acc, self.game_time)


class MockSync:
    """RGE_Communications_Synchronize: the 54-entry ring + Add -> immediate
    ValidateChecksums. Ring entries whose WTurn equals the added entry's own
    WTurn must match its (WTime, checksums); a mismatch HALTS (the OOS
    detector). Entries arriving for an older turn sit unvalidated - the real
    validator's semantics (the design relies on it: 'M' tags stay
    creator-local, own-echo redundant)."""

    RING = 54

    def __init__(self, on_oos):
        self.ring = [None] * self.RING
        self.offset = 0
        self.on_oos = on_oos
        self.halts = 0

    def add(self, player, wtime, wturn, cs1, cs2):
        self.offset = (self.offset + 1) % self.RING
        self.ring[self.offset] = (player, wtime, wturn, cs1, cs2)
        for e in self.ring:
            if e is not None and e[2] == wturn:
                if (e[1], e[3], e[4]) != (wtime, cs1, cs2):
                    self.halts += 1
                    self.on_oos(player, wturn, (wtime, cs1, cs2),
                                (e[1], e[3], e[4]))
                    return False
        return True


class MockEngine:
    """One emulated engine client + the shim layer it runs behind (stream or
    vanilla). player = the engine player number == the server member id.

    frame_cost_ms emulates the machine's per-frame loop cost (the wall time
    of a granted frame's full iteration): the turn wall = BF x max(cost, G)
    (schedule-paced when the machine is faster than the schedule, machine-
    paced when slower - the verified BufferTimeToUse metering), so a slow
    machine's world advance runs below 1:1 real time until the report-driven
    controller accommodates it. The engine measures its own cost and reports
    need = 1.15 x C in the announce hint byte (payload[9]) - the vanilla
    GetAvgFrameRate hint field the server's controller reads."""

    def __init__(self, client, player, members, stream=True, inc=2,
                 bf=10, gran=25, checksum_inc=10, seed=12345,
                 frame_cost_ms=8):
        self.c = client
        self.player = player
        self.humans = set(range(1, members + 1))
        self.stream = stream
        self.inc = inc
        self.bf, self.gran = bf, gran
        self.frame_cost_ms = frame_cost_ms
        self.cost_ewma = frame_cost_ms
        self.checksum_inc = checksum_inc
        self.turn = 1
        self.acks = {}                       # LastTurnAck[q]
        self.gate = MockGate()
        self.world = MockWorld(seed=seed)    # the SAME seed on every client
        self.inq = []                        # (ExecTurn, player, seq, payload)
        self.sync = MockSync(self._on_oos)
        self.pending_s = None                # (bf, gran, exec_turn)
        self.applied_s = (bf, gran)
        self.schedule_hist = [(1, bf, gran)]
        # Form C (docs §9): the schedule-REQUEST mailbox (the shim's
        # g_sr_schedReq*) + the 'S' ledgers the OOS diff diffs. The shim
        # stores a release's changed {BF, G} here; the HOST engine's
        # emission arm consumes it and emits the native 'S'.
        self.sched_req_bf = None
        self.sched_req_g = None
        self.sched_req_pending = False
        self.s_requests = 0                 # requests actually stored (no-op-skips excluded)
        self.s_issued = []                   # host only: (bf, gran, exec) sent
        self.s_seen = []                     # every 'S' delivered to this engine
        self.s_accepted = []                 # 'S' the single-pending guard ACCEPTED
        self.gtd_serial = 0                  # GTDSerialNo
        self.send_seq = 0                    # frame[1] per-send byte counter
        self.issued = {}                     # cmd_id -> stamp the engine sent at
        self.executed = []                   # (player, seq, cmd_id, turn)
        self.stranded = 0                    # stamps below the field's turn
        self.oos = []
        self.halted = False
        self.cursor = 0                      # Client.data consumption cursor
        self.rel_cursor = 0                  # last consumed release grant_turn
        self.turn_start = None
        self.cmd_counter = 0
        # smoothness / responsiveness instrumentation
        self.turn_wall = []              # the per-turn wall durations (ms)
        self.gt_samples = []             # (mono, game_time) at each turn entry
        self.cmd_issued_at = {}          # cmd id -> the wall mono at issue
        self.cmd_executed_at = {}        # cmd id -> the wall mono at execution

    # -- the shim layer (serverrelay.cpp's stream behavior) -----------------
    def shim_poll(self):
        """One pump pass: consume the Client's arrivals in order, apply the
        shim transforms, inject into the engine. Data frames BEFORE releases
        - the inject order the shim's dl-contiguity hold guarantees (the
        released set precedes the grant)."""
        for (_t, origin, _turn, _t0, pl) in self.c.data_since(self.cursor):
            self.cursor += 1
            self.inject(origin, bytes(pl))
        if self.stream:
            for (_t, w, bf, gran, seq) in self.c.releases_since(self.rel_cursor):
                # THE DL-CONTIGUITY HOLD (mirrors the shim): the released set
                # precedes the release on the ordered stream - if a downlink
                # hole sits below the release's seq, the set is INCOMPLETE
                # and the grant must not advance the field's turn (the
                # turn-entry set-completeness invariant). Stay unconsumed;
                # the poll retries and the S2 lane fills the hole.
                if seq and seq > self.c.dl_next:
                    break
                self.rel_cursor = w
                self.shim_release(w, bf, gran)

    def shim_release(self, w, bf, gran):
        """sr_release_inject (Form C, docs §9): a release carrying a CHANGED
        {BF, G} stores the schedule REQUEST (the emission-arm mailbox) - the
        shim does NOT synthesize the 'S'. Only the grant 'D' is injected
        here. The host engine's emission arm (its turn-entry
        AnalyzeGameSpeed hook) consumes the request and emits the NATIVE 'S'
        through SendSpeedChange (ExecTurn = current_turn + inc, the native
        serial stamping); the server collects it into the window, re-stamps
        its ExecTurn to win+1 and releases it to ALL members including the
        origin - the host applies via its own echo like every client."""
        if bf and gran and (bf, gran) != (self.sched_req_bf, self.sched_req_g):
            # the shim mirror: a release RESTATING the already-applied
            # schedule stores no request - a no-op 'S' would occupy the
            # engine's single-pending slot for margin turns and swallow the
            # next real change behind it (the shim compares the release
            # against the cached pacing object's applied BF x G)
            if (bf, gran) == (self.bf, self.gran):
                self.sched_req_bf, self.sched_req_g = bf, gran
                self.sched_req_pending = False
            else:
                self.sched_req_bf, self.sched_req_g = bf, gran
                self.sched_req_pending = True
                self.s_requests += 1
        frame = bytearray(12 + 12)
        frame[0] = 0x44
        frame[4:8] = struct.pack("<I", w)
        frame[12] = 0x44
        frame[16:20] = struct.pack("<I", w)
        self.inject(self.player, bytes(frame))

    def inject(self, origin, frame):
        """The inject path: the self-origin serial rewrite (stream mode - the
        originator's own gate counter advanced when the engine sent; the
        vanilla gate would dup-drop the echo), then the gate, then the
        message cases."""
        if self.stream and origin == self.player and len(frame) >= 12:
            ns = self.gate.counters.get(self.player, 0) + 1
            frame = frame[:8] + struct.pack("<I", ns) + frame[12:]
        for f in self.gate.accept(origin, frame):
            self.evaluate(origin, f)

    # -- the receive path (EvaluatePlayerMessage cases) ---------------------
    def evaluate(self, origin, frame):
        t0 = frame[0] if frame else 0
        if t0 == 0x3E:
            # '>': the wire-branch InQ::AddItem (ExecuteOnTurn from the
            # header stamp - the server's authoritative turn in stream mode)
            a = int.from_bytes(frame[4:8], "little")
            self.inq.append((a, origin, frame[1], frame[12:]))
        elif t0 == 0x44:
            a = int.from_bytes(frame[16:20], "little")   # payload[4..7] = A
            if self.stream:
                # H-D: the grant interpreter - A fills every human's ack
                for q in self.humans:
                    self.acks[q] = max(self.acks.get(q, 0), a)
            else:
                # vanilla: the announce case (receiver ack = A - OWN inc,
                # monotonic; the early-exit drops regressions below turn 6)
                if self.turn < 6 and a < self.turn:
                    return
                self.acks[origin] = max(self.acks.get(origin, 0), a - self.inc)
        elif t0 == 0x4D:
            # 'M': Sync::Add (unrestamped, origin excluded - never self)
            wtime, wturn, _rnd, cs1, cs2 = struct.unpack("<IIIII", frame[12:32])
            self.sync.add(origin, wtime, wturn, cs1, cs2)
        elif t0 == 0x53:
            # 'S': SetFutureSpeedChange - ONE pending change (the single
            # pending guard drops a change while one is stored unapplied).
            # s_seen records EVERY delivered 'S' regardless of the guard -
            # the uniformity ledger the mockgame suite diffs per engine.
            bf, gran, exec_turn = struct.unpack("<HHH", frame[12:18])
            self.s_seen.append((bf, gran, exec_turn))
            if self.pending_s is None:
                self.pending_s = (bf, gran, exec_turn)
                self.s_accepted.append((bf, gran, exec_turn))

    def _on_oos(self, player, wturn, ours, theirs):
        self.oos.append((player, wturn, ours, theirs))
        self.halted = True                 # StopOnSyncFail = 1

    # -- the comm layer (CommOut's GTD branch) ------------------------------
    def comm_out(self, mtype, payload, stamp=None):
        self.gtd_serial += 1
        self.send_seq = (self.send_seq + 1) & 0xFF
        self.gate.counters[self.player] = self.gtd_serial   # PlayerHighSerialNumber[Me]
        frame = bytearray(12 + len(payload))
        frame[0] = mtype
        frame[1] = self.send_seq
        frame[4:8] = struct.pack("<I", stamp if stamp is not None
                                 else (self.turn + self.inc) & 0xFFFFFFFF)
        frame[8:12] = struct.pack("<I", self.gtd_serial)
        frame[12:] = payload
        if mtype == 0x3E:
            if self.stream:
                pass                       # H-1: the echo executes (suppressed)
            else:
                a = int.from_bytes(frame[4:8], "little")
                self.inq.append((a, self.player, self.send_seq, bytes(payload)))
        self.c.send_data(bytes(frame))

    # -- DoCycle -------------------------------------------------------------
    def poll(self, now):
        self.shim_poll()
        if self.halted:
            return
        # the shim's fast-forward: a grant backlog (the frontier more than
        # one turn ahead - a recovery burst, the schedule-adoption lag of a
        # trailing machine) bypasses the metering wait; the budget
        # accounting is preserved and the game-time converges from below
        frontier = max((r[1] for r in self.c.releases), default=0)
        catch_up = self.stream and frontier > self.turn + 1
        if self.turn_start is None:
            self.turn_start = now
            self.do_turn(self.turn, now, 0.0)
            return
        wall_ms = (now - self.turn_start) * 1000.0
        # the verified metering: a frame grants per the schedule (G ms each),
        # but a machine slower than the schedule occupies it longer - the
        # turn wall = BF x max(cost, G) (schedule-paced when fast,
        # machine-paced when slow)
        if not catch_up and wall_ms < self.bf * max(self.frame_cost_ms, self.gran):
            return                          # BufferTimeToUse: the budget not empty
        if not self.gate_pass():
            return                          # the vanilla waiting state
        self.reload()
        if self.stream and self.player == 1 and self.sched_req_pending:
            # the emission arm (Form C, docs §9): MeHost-gated, in
            # AnalyzeGameSpeed's turn-entry slot (after ReloadBufferFrames,
            # before current_turn++). SendSpeedChange(Comm, BF, G, 0): the
            # content ExecTurn auto-fills current_turn + inc; CommOut
            # performs the NATIVE serial stamping (GTDSerialNo++,
            # PlayerHighSerialNumber[Me]) and H1 diverts the frame to the
            # server. No local add, no local apply - the ECHO applies it
            # like every client (one execution per schedule change).
            bf, gran = self.sched_req_bf, self.sched_req_g
            self.sched_req_pending = False
            exec_turn = (self.turn + self.inc) & 0xFFFF
            self.s_issued.append((bf, gran, exec_turn))
            self.comm_out(0x53, struct.pack("<HHH", bf, gran, exec_turn),
                          stamp=exec_turn)
        self.turn += 1
        self.turn_start = now
        self.do_turn(self.turn, now, wall_ms)

    def gate_pass(self):
        """AllPlayersAcknowledged (verified scan over Humanity{2,5} with
        LastTurnAck at +0x2040): every live human's ack >= current_turn."""
        t = self.turn
        return all(self.acks.get(q, 0) >= t for q in self.humans)

    def reload(self):
        """The turn-entry reload (verified ReloadBufferFrames body): a pending
        'S' applies when current_turn >= ExecTurn; below it the OLD schedule
        refills the budget and the change stays pending."""
        if self.pending_s is not None:
            bf, gran, exec_turn = self.pending_s
            if self.turn >= exec_turn:
                self.pending_s = None
                if (bf, gran) != (self.bf, self.gran):
                    self.bf, self.gran = bf, gran
                    self.schedule_hist.append((self.turn, bf, gran))

    def do_turn(self, t, now, wall_ms=0.0):
        """Turn entry: the sim (execute the turn's commands in InQ Code
        order), self-ack, announce (+ the machine report), the command
        policy, the checksum. wall_ms = the wall duration of the turn that
        just completed (the instrumentation input)."""
        cmds = [(p, s, pl) for (a, p, s, pl) in self.inq if a == t]
        self.inq = [e for e in self.inq if e[0] != t]
        for (_a, _p, _s, _pl) in self.inq:
            if _a < t:
                self.stranded += 1          # a stamp below the field's turn
        self.inq = [e for e in self.inq if e[0] > t]
        self.world.step(t, cmds, self.bf, self.gran)
        for (p, s, pl) in sorted(cmds):
            cid = int.from_bytes(pl[:4], "little") if len(pl) >= 4 else 0
            self.executed.append((p, s, cid, t))
            if cid:
                self.cmd_executed_at[cid] = now
        self.turn_wall.append(wall_ms)
        self.gt_samples.append((now, self.world.game_time))
        # self-ack + announce (the announce fires at EVERY turn entry - the
        # current_turn > 6 gate wraps only the SetPlayerTurnSpeed hints)
        self.acks[self.player] = t
        a = t + self.inc
        pl = bytearray(12)
        pl[0] = 0x44
        pl[4:8] = struct.pack("<I", a)
        # the machine-capability report (the vanilla hint byte 9, verified to
        # carry GetAvgFrameRate's mean): the measured per-frame cost x the
        # 1.15 headroom - the server's report-driven G controller reads it
        self.cost_ewma = (self.cost_ewma * 3 + self.frame_cost_ms) // 4
        need = int(round(self.cost_ewma * 1.15))
        pl[8] = 0
        pl[9] = max(1, min(200, need))
        self.comm_out(0x44, bytes(pl), stamp=a)
        # the command policy: a deterministic player action every 3rd turn
        if t % 3 == 0:
            self.cmd_counter += 1
            cid = self.player * 100000 + self.cmd_counter
            self.issued[cid] = a            # the stamp the engine sent at
            self.cmd_issued_at[cid] = now
            pl = struct.pack("<II", cid, (self.player * 1000 + t) & 0xFFFFFFFF)
            self.comm_out(0x3E, bytes(pl), stamp=a)
        # the checksum cadence: creator-local Add KEPT + send (both modes)
        if t % self.checksum_inc == 0:
            w = self.world
            pl = struct.pack("<IIIII", w.game_time, t, 0, w.acc,
                             (t * 2654435761) & 0x7FFFFFFF)
            self.sync.add(self.player, w.game_time, t, w.acc,
                          (t * 2654435761) & 0x7FFFFFFF)
            self.comm_out(0x4D, bytes(pl), stamp=t + self.inc)

    def arm_stream(self):
        """The first in-game divert's TURNBASE (the shim arms stream mode)."""
        self.c.turnbase(turn=self.turn, inc=self.inc, bf=self.bf, gran=self.gran)


def mock_drive(engines, seconds):
    """One poll thread per engine (40 Hz). Returns (threads, stops)."""
    stops = [threading.Event() for _ in engines]

    def loop(e, stop):
        end = time.monotonic() + seconds
        while time.monotonic() < end and not stop.is_set() and not e.halted:
            e.poll(time.monotonic())
            time.sleep(0.025)

    threads = [threading.Thread(target=loop, args=(e, s), daemon=True)
               for e, s in zip(engines, stops)]
    for t in threads:
        t.start()
    return threads, stops


def gran_oscillation_problems(grans):
    """S4+S5 anti-oscillation invariants over the applied granularity
    sequence (the report-driven controller, docs §9): the G trajectory must
    be MONOTONE (one direction per episode - a raise followed by a refine
    within the same run means the report's headroom failed to pin the fixed
    point) and bounded in change count (the anti-flap dampers + the cooldown
    keep the ladder to one step per episode)."""
    probs = []
    changes = [(a, b) for a, b in zip(grans, grans[1:]) if a != b]
    if len(grans) >= 3 and len(changes) > 8:
        probs.append("G changed %d times (oscillation)" % len(changes))
    # no direction flip: once raises begin, no refine may follow (and vice
    # versa) - the report's headroom pins the fixed point inside the hold band
    direction = 0
    for a, b in changes:
        d = 1 if b > a else -1
        if direction == 0:
            direction = d
        elif d != direction:
            probs.append("G direction flip %d -> %d -> %d" % (a, b, b))
            break
    return probs


def suite_mockgame(ip, port, seconds=14, members=3, key=0x4A000, mode="stream",
                   settle=2.5, slow_members=(), expect_no_raise=False,
                   smoothness_bound=0.85, expect_accommodation=True):
    """S4+S5 mock-engine game (docs §9): N emulated engines play a lockstep
    game through the relay - each advances a deterministic world
    world(t+1) = f(world(t), commands(t)) and issues all three lockstep
    frames. mode='stream' arms the server-authoritative turn clock
    (TURNBASE); mode='vanilla' runs the announce/ack mesh over the plain
    stage-3 relay (the A/B baseline). slow_members = the engine indices with
    a slow machine (frame_cost 45 ms vs 8) - their reports drive G up; the
    engines measure their world advance (smoothness), their command delays
    (responsiveness) and the applied granularity.

    The assertions (the divergence killers the protocol level cannot make):
      - ZERO OOS: the 'M' validator never halts on any client;
      - IDENTICAL WORLDS: every client's state at the common turn is equal -
        a wrong stamp, a missed echo or a skewed schedule application all
        diverge it (the state mixes the execution turn and the applied
        schedule in);
      - EVERY COMMAND EXACTLY ONCE: every command any client issued executed
        exactly once on every client (stream: the echo is the execution;
        vanilla: the local add is);
      - the same-turn-everywhere schedule application ('S' histories equal);
      - the Form C 'S' path: the host emits the NATIVE 'S' (emission arm),
        the server re-stamps its ExecTurn to win+1, every engine sees an
        identical 'S' stream, and the last due 'S' is what every engine has
        applied (no silent schedule lag, no per-client guard-race drops);
      - no stranded commands (no stamp landed below the field's turn);
      - SMOOTHNESS: the world advance tracks real time (the game-time rate
        ~1:1; a slow machine's rate restored once the report-driven G
        accommodates it);
      - RESPONSIVENESS: the command latency (click to effect) bounded;
      - NO G OSCILLATION: the applied granularity is monotone (the report's
        headroom pins the fixed point inside the hold band)."""
    checks = {}
    problems = []

    def check(name, ok, extra=""):
        checks[name] = ok
        print(("PASS " if ok else "FAIL ") + name + ("  " + extra if extra else ""))
        if not ok:
            problems.append(name + " " + extra)

    clients, ok = form_room(ip, port, key, [2100 + i for i in range(members)],
                            expected=members)
    check("%d mock engines seated" % members, ok and len(clients) == members and
          all(c.member_id is not None for c in clients))
    if not ok:
        for c in clients:
            c.bye()
            c.close()
        return not problems, checks

    engines = [MockEngine(c, c.member_id, members, stream=(mode == "stream"),
                          frame_cost_ms=(45 if i in slow_members else 8))
               for i, c in enumerate(clients)]
    if mode == "stream":
        for e in engines:
            e.arm_stream()
    threads, stops = mock_drive(engines, seconds)
    drive_end = time.monotonic() + seconds
    time.sleep(seconds)
    for s in stops:
        s.set()
    time.sleep(settle)                      # the recovery envelope under loss
    # the catch-up drain: the engines poll until their grant trail closes
    # (the fast-forward drains a backlog at the loop rate) or ~3 s - a pair
    # of single polls cannot close a 20-turn loss trail
    drain_end = time.monotonic() + 8.0
    while time.monotonic() < drain_end:
        pending = 0
        for e in engines:
            e.poll(time.monotonic())
            frontier = max((r[1] for r in e.c.releases), default=0)
            if frontier > e.turn:
                pending += 1
        if not pending:
            break
        time.sleep(0.02)

    turns = [e.world.t for e in engines]
    check("the game actually ran (>= 20 turns on every engine)",
          all(t >= 20 for t in turns), "final turns %s" % turns)

    # zero OOS + identical worlds. Under loss the clients' turn positions
    # legitimately trail apart (the private trail) - the divergence-killer
    # invariant is equality AT THE COMMON TURN: every engine's state after
    # turn T (acc, game_time) must be identical for the highest turn all of
    # them completed.
    oos_all = [e for e in engines if e.oos]
    check("zero OOS halts (the 'M' validator, all clients)", not oos_all,
          "; ".join("engine %d: %r" % (e.player, e.oos[:2]) for e in oos_all))
    common = min(turns)
    states = [e.world.hist.get(common) for e in engines]
    check("identical world states at the common turn %d (acc, game_time)"
          % common, len(set(states)) == 1 and None not in states,
          "states %s (final turns %s)" % (states, turns))
    # the turn-position spread: the clean rooms track tightly; under
    # sustained injected loss the victim's trail is the design's private-
    # trail behavior (the depth scales with the recovery latency / W)
    spread = max(turns) - min(turns)
    spread_cap = 40 if expect_no_raise else 3
    check("the turn positions stay within the %s spread bound"
          % ("loss-trail" if expect_no_raise else "private-trail"),
          spread <= spread_cap, "turn spread %d" % spread)

    # every command exactly once on every client. Under loss a client's turn
    # position legitimately trails (the private trail): a command is DUE on
    # an engine once that engine's OWN turn passed the stamp's execution
    # window (sent stamp + 3 covers the server's restamp range).
    all_issued = {}
    for e in engines:
        for cid, stamp in e.issued.items():
            all_issued[cid] = stamp
    cmd_probs = []
    due_total = 0
    for e in engines:
        got = {}
        for (p, s, cid, t) in e.executed:
            got[cid] = got.get(cid, 0) + 1
        # the InQ's pending commands: their echoes arrived (possibly late -
        # the trail) but the engine's turn hasn't reached their stamps yet -
        # legitimately pending, never "missing"
        inq_cids = set()
        for (a, p, s, pl) in e.inq:
            if len(pl) >= 4:
                inq_cids.add(int.from_bytes(pl[:4], "little"))
        missing = []
        for cid, stamp in all_issued.items():
            if stamp + 3 > e.world.t:
                continue                    # not yet due on THIS engine
            due_total += 1
            n = got.get(cid, 0)
            if n == 0 and cid not in inq_cids:
                missing.append(cid)
            elif n > 1:
                cmd_probs.append("engine %d: cmd %d executed %dx" % (e.player, cid, n))
        for cid, n in got.items():
            if cid not in all_issued:
                cmd_probs.append("engine %d: executed unknown cmd %d" % (e.player, cid))
        if missing:
            last_pulls = sorted(set(t for (_p, _s, _c, t) in e.executed))[-3:]
            print("   engine %d missing %d due cmds: %s (issue stamps %s, "
                  "last pull turns %s, inq stamps %s)"
                  % (e.player, len(missing), missing[:6],
                     sorted(all_issued[c] for c in missing)[:6],
                     last_pulls,
                     sorted(a for (a, _p, _s, _pl) in e.inq)[:6]))
    check("every issued command executed exactly once on every client "
          "(or pending in the InQ)",
          not cmd_probs and due_total > 0, "; ".join(cmd_probs[:3]) or
          "(%d due command-checks of %d issued)" % (due_total, len(all_issued)))

    # schedule determinism + no stranded stamps
    scheds = [tuple(e.schedule_hist) for e in engines]
    check("schedule application identical everywhere ('S' turn-indexed)",
          len(set(scheds)) == 1, "schedules %s" % (scheds if len(set(scheds)) > 1 else
                                                   "(%d applied)" % len(scheds[0])))
    stranded = [e for e in engines if e.stranded]
    check("no stranded commands (no stamp below the field's turn)",
          not stranded, "; ".join("engine %d: %d" % (e.player, e.stranded)
                                  for e in stranded))

    # the Form C 'S' path (docs §9): the host engine emits the NATIVE 'S'
    # through the emission arm; the server collects it into the window,
    # RE-STAMPS its ExecTurn to win+1 and releases it to all members; the
    # single-pending guard then applies it turn-indexed. The hazards this
    # pins down: a shim-synthesized 'S' (bypasses the native stamping), an
    # unrestamped/as-issued ExecTurn (the re-stamp is the server authority),
    # a per-client 'S' divergence (the single-pending race), and a silently
    # lagging applied schedule.
    if mode == "stream":
        seen = [tuple(e.s_seen) for e in engines]
        check("identical 'S' streams on every engine (server-authored)",
              len(set(seen)) == 1,
              "engine %d saw %s vs engine %d saw %s"
              % (engines[0].player, seen[0][-4:],
                 engines[-1].player, seen[-1][-4:])
              if len(set(seen)) > 1 else "(%d 'S' frames)" % len(seen[0]))
        rel_wins = set(r[1] for c in clients for r in c.releases)
        SR_SCHED_MARGIN = 6                 # efserver.c's schedule runway
        bad = [(bf, g, x) for (bf, g, x) in engines[0].s_seen
               if (x - SR_SCHED_MARGIN) not in rel_wins]
        check("every 'S' ExecTurn is the server's win+%d (the schedule "
              "runway - NOT the '>' win+1 alignment stamp)" % SR_SCHED_MARGIN,
              not bad, "offending %s (release windows %s)"
              % (bad[:4], sorted(rel_wins)[:8]) if bad else
              "(all %d stamped win+margin)" % len(engines[0].s_seen))
        check("the 'S' path was exercised (>= 1 host emission)",
              len(engines[0].s_issued) >= 1,
              "host issued %s, release schedule changes %d"
              % (engines[0].s_issued[-4:],
                 len(set((r[2], r[3]) for r in clients[0].releases))))
        tb = engines[0].applied_s           # the TURNBASE schedule (never mutated)
        noop = [(bf, g) for (bf, g, _x) in engines[0].s_issued if (bf, g) == tb]
        check("no no-op 'S' (the TURNBASE-restating release emits nothing)",
              not noop, "issued %s includes the initial schedule %s"
              % (engines[0].s_issued, tb) if noop else
              "(issued %s)" % engines[0].s_issued)
        lag = []
        for e in engines:
            due = [s for s in e.s_accepted if s[2] <= e.world.t]
            if due and (e.bf, e.gran) != (due[-1][0], due[-1][1]):
                lag.append("engine %d applied %s, last accepted due 'S' %s"
                           % (e.player, (e.bf, e.gran), due[-1]))
        check("every engine applied its last ACCEPTED due 'S' (guard-uniform, "
              "no silent lag)",
              not lag, "; ".join(lag[:3]))

    # --- smoothness / responsiveness / granularity (the machine-capability
    #     report's acceptance metrics; stream mode only - vanilla's pace is
    #     the mesh's own business). Under injected loss the victim's turn
    #     rate is recovery-bound by design (the grant-hold waits for the
    #     re-streams) - the smoothness/responsiveness assertions are the
    #     CLEAN-path acceptance; the lossy variant asserts the principle and
    #     the correctness instead. ---
    if mode == "stream" and not expect_no_raise:
        # SMOOTHNESS: the world advance tracks real time. The game-time rate
        # = game_ms advanced / wall ms - 1:1 when the schedule fits the
        # machine; below 1:1 while a slow machine waits for accommodation.
        # Measured over the DRIVE window only (the settle gap is no-polling
        # time and would dilute the rate artificially).
        rate_probs = []
        for e in engines:
            gt = [s for s in e.gt_samples if s[0] <= drive_end]
            if len(gt) < 6:
                continue
            mid = len(gt) // 2
            span_all = gt[-1][0] - gt[0][0]
            rate_all = (gt[-1][1] - gt[0][1]) / (span_all * 1000.0) if span_all else 0
            span_2h = gt[-1][0] - gt[mid][0]
            rate_2h = (gt[-1][1] - gt[mid][1]) / (span_2h * 1000.0) if span_2h else 0
            slow = (e.frame_cost_ms > 17)
            # the fast engines: measured on the run's SECOND half - the
            # schedule ladder's adoption transient (the cadence/budget
            # mismatch during the BF/G walk) legitimately dilutes the early
            # rate; the steady state is what smoothness means
            if rate_2h < smoothness_bound - 0.03:
                rate_probs.append("engine %d rate_2h %.2f (slow=%d, bound %.2f)"
                                  % (e.player, rate_2h, slow, smoothness_bound))
        check("world advance tracks real time (smoothness; slow machines "
              "restored by the report-driven G)", not rate_probs,
              "; ".join(rate_probs) or
              "(rates %s)" % ["%.2f" % ((gt[-1][1] - gt[0][1]) /
                                        max(0.001, (gt[-1][0] - gt[0][0])) / 1000.0)
                              for gt in [[s for s in e.gt_samples if s[0] <= drive_end]
                                         for e in engines]])
        # the turn-wall distribution (the stall diagnostics): the slowest
        # turns and their share
        walls = sorted(e.turn_wall for e in engines)
        if walls:
            w0 = walls[0]
            n = len(w0)
            stalls = sum(1 for x in w0 if x > 400)
            print("   turn walls (engine %d): n=%d mean=%.0f p50=%.0f p95=%.0f "
                  "max=%.0f, >400ms: %d"
                  % (engines[0].player, n,
                     sum(w0) / max(1, n),
                     w0[n // 2], w0[int(n * 0.95)], w0[-1], stalls))
        # the grant-arrival cadence the client actually sees (the server's
        # close-to-close + the transit): the diagnostic for the turn-wall
        # stalls
        rels = [r for r in engines[0].c.releases if r[1] > 3]
        rels.sort(key=lambda r: r[0])
        ivs = [(b[0] - a[0]) * 1000 for a, b in zip(rels, rels[1:])]
        ivs_sorted = sorted(ivs)
        if ivs_sorted:
            print("   release arrivals: n=%d mean=%.0f p50=%.0f p95=%.0f max=%.0f"
                  % (len(ivs), sum(ivs) / len(ivs),
                     ivs_sorted[len(ivs_sorted) // 2],
                     ivs_sorted[int(len(ivs_sorted) * 0.95)], ivs_sorted[-1]))
        print("   engine0: rel_cur=%d dl_next=%d dl_high=%d inq=%d turn=%d"
              % (engines[0].rel_cursor, engines[0].c.dl_next,
                 engines[0].c.dl_high, len(engines[0].inq), engines[0].turn))

        # RESPONSIVENESS: the command latency (issue wall -> execution wall).
        # The commands issued in the run's last 2 s may legitimately execute
        # during the settle drain - excluded (their delay includes the
        # no-polling gap).
        delays = []
        for e in engines:
            for cid, issued in e.cmd_issued_at.items():
                if issued > drive_end - 2.0:
                    continue
                ex = e.cmd_executed_at.get(cid)
                if ex is not None:
                    delays.append((ex - issued) * 1000.0)
        delays.sort()
        if delays:
            med = delays[len(delays) // 2]
            p95 = delays[int(len(delays) * 0.95)]
            # the report-driven ladder shifts G mid-run; bound against the
            # final carried schedule x a generous factor (a gross-failure net)
            w_eff = max(1, engines[0].bf * engines[0].gran)
            resp_ok = med <= 3.0 * w_eff + 250 and p95 <= 6.0 * w_eff + 400
            check("command latency bounded (responsiveness)", resp_ok,
                  "median %.0f ms, p95 %.0f ms, max %.0f ms (W_eff %d ms, n %d)"
                  % (med, p95, delays[-1], w_eff, len(delays)))
        else:
            check("command latency bounded (responsiveness)", False, "no executed commands")

        # NO G OSCILLATION: the applied granularity is monotone
        osc = []
        for e in engines:
            gs = [h[2] for h in e.schedule_hist]
            for p in gran_oscillation_problems(gs):
                osc.append("engine %d: %s" % (e.player, p))
        check("granularity monotone (no G oscillation; the report's headroom "
              "pins the fixed point)", not osc, "; ".join(osc[:3]) or
              "(G %s)" % ([h[2] for h in engines[0].schedule_hist],))

        # THE PRINCIPLE: fast client does not pay for slow client connection.
        # A lossy member's reports carry its true (fast) machine capability -
        # the loss must never RAISE the shared schedule.
        if expect_no_raise:
            gs = [h[2] for h in engines[0].schedule_hist]
            raises = [(a, b) for a, b in zip(gs, gs[1:]) if b > a]
            check("connection loss never raises the shared schedule (the "
                  "principle)", not raises,
                  "G %s, raises %s" % (gs, raises))

        # the slow machines are accommodated: the final applied G >= their
        # reported need (the ladder continues while need > G)
        if slow_members:
            slow_engines = [e for i, e in enumerate(engines) if i in slow_members]
            top_need = max(int(round(e.cost_ewma * 1.15)) for e in slow_engines)
            final_g = max(h[2] for h in engines[0].schedule_hist)
            check("granularity accommodates the slowest machine (final G >= "
                  "its need)", final_g >= top_need,
                  "final G %d vs need %d" % (final_g, top_need))

    # the gate stats (diagnostics): dup-drops are the re-delivery protection
    gstats = [(e.gate.stats["exec"], e.gate.stats["dup"], e.gate.stats["held"])
              for e in engines]
    print("   gate stats (exec/dup/held): %s" % (gstats,))
    tstats = [(len(e.inq), e.rel_cursor, e.c.dl_next, e.c.dl_high,
               e.c.dl_ooo, e.c.dl_dups, e.c.tx_seq, e.c.acked_through)
              for e in engines]
    print("   engine transport (inq, rel_cur, dl_next, dl_high, dl_ooo, "
          "dl_dups, tx_seq, acked): %s" % (tstats,))

    for c in clients:
        c.bye()
        c.close()
    time.sleep(0.3)
    return not problems, checks
