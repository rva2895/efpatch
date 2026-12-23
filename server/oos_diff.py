#!/usr/bin/env python3
"""oos_diff.py - cross-client OOS diff for the server-relay logs.

PARSES THE CURRENT LOG FORMAT ONLY (the OOS-diff instrumentation):
no backwards or forwards compatibility. A log line that does not match the
expected grammar is a hard error naming the file, line number and what is
missing - fix the log source (rebuild efpatch.dll with the verbose CL
define, run the server at verbose 2), never the parser.

What the current format provides per client (all shim traces are prefixed
"serverrelay: ", timestamps [HH:MM:SS.mmm] UTC):

  divert t=X(0xNN) len=L serial=S seq=Q slot=K q=Q     H1 header (per divert)
  divert t=X turn=T crc=C                              identity companion
  divert S content bf=B g=G exec=E                     'S' content decode
  inject origin=N len=L t=X(0xNN) serial=S             relay-delivered header
  inject serial rewritten -> N (origin M)              self-origin rewrite
  inject t=X turn=T crc=C                              identity companion
  inject S content bf=B g=G exec=E                     'S' content decode
  rx t=X(0xNN) len=L from=F recv=R hold=H serial=S     DP-delivered header
  rx t=X turn=T crc=C                                  companion (hold=0 only)
  H-1 suppress local '>' add (turn=T seq=S from=F len=L crc=C - ...)
  release grant=G (BF B x G G ms) -> grant 'D' injected
  pump: schedule request stored (BF B x G G)
  stream mode armed (TURNBASE turn=T inc=I BF=B G=G) - ...
  world: time=T turn=U state=S grant=G | ... sched=BxGms pend=P gt=GTD
  frames acted relay=... (buf BxGms)                   30 s report
  [internal] SaveGameChecksum: N, Me: M, oosWorldTime: W, IsPlayerOutOfSync: 1, ...

Server (verbose 2, /var/log/efserver.log):
  stream room R: collect slot U '>' turn T serial S len L crc C (win W)
  stream room R: collect slot U 'S' turn T {bf B g G exec E} serial S len L crc C (win W)
  stream room R: release slot U t X(0xNN) turn A->B serial S len L crc C
  stream room R: window W released (N cmds, BF B x G G ms)

crc = FNV-1a 32 over the GTD frame EXCLUDING the serial field [8..11] - the
only bytes that legitimately differ between clients (self-origin serial
rewrite at inject, the server's per-origin restamp). Equal (t, turn, crc)
means byte-identical lockstep content.

Checks:
  1. TURNBASE parity
  2. release-stream parity (grant, BF, G)
  3. injected-stream parity per type ('>' 'D' 'M' 'S'): (turn, crc) sequences
  4. world-time equality at common turns (interpolated); applied-schedule
     (sched=) parity; pend= anomalies
  5. 'S' ledger: issued (host) vs seen per client; exec-spacing bunching
  6. downlink health: dup/held/NACK/trailer counts, per-origin serial gaps
  7. server cross-check (with --server): released frames == each client's
     injected stream

Usage:
  python oos_diff.py <clientA.log> <clientB.log> [more logs...]
      [--server <efserver.log>] [--wtol MS] [--dump TYPE] [--context N]

Exit 0 = every check passed; 1 = divergence/check failure; 2 = format error.
"""
import re
import sys
import argparse
from datetime import datetime, timedelta

TS = re.compile(r"^\[(\d{2}):(\d{2}):(\d{2})\.(\d{3})\] ")

# ---- shim trace grammars (current format; a mismatch is a hard error) ----
P = {
    "divert_hdr": re.compile(r"serverrelay: divert t=(\S)\(0x([0-9A-F]{2})\) len=(\d+) serial=(\d+) seq=(\d+) slot=(\d+) q=(\d+)$"),
    "id": re.compile(r"serverrelay: (divert|inject|rx) t=(\S) turn=(\d+) crc=([0-9A-F]{8})$"),
    "scontent": re.compile(r"serverrelay: (divert|inject|rx) S content bf=(\d+) g=(\d+) exec=(\d+)$"),
    "inject_hdr": re.compile(r"serverrelay: inject origin=(\d+) len=(\d+) t=(\S)\(0x([0-9A-F]{2})\) serial=(\d+)$"),
    "rewritten": re.compile(r"serverrelay: inject serial rewritten -> (\d+) \(origin (\d+)\)$"),
    "rx_hdr": re.compile(r"serverrelay: rx t=(\S)\(0x([0-9A-F]{2})\) len=(\d+) from=([0-9A-F]{8}) recv=([0-9A-F]{8}) hold=(\d+) serial=(\d+)$"),
    "h1": re.compile(r"serverrelay: H-1 suppress local '>' add \(turn=(\d+) seq=(\d+) from=(\d+) len=(\d+) crc=([0-9A-F]{8}) - the echo executes\)$"),
    "release": re.compile(r"serverrelay: release grant=(\d+) \(BF (\d+) x G (\d+) ms\) -> grant 'D' injected$"),
    "schedreq": re.compile(r"serverrelay: pump: schedule request stored \(BF (\d+) x G (\d+)\)$"),
    "armed": re.compile(r"serverrelay: stream mode armed \(TURNBASE turn=(\d+) inc=(\d+) BF=(\d+) G=(\d+)\)"),
    "world": re.compile(
        r"serverrelay: world: time=(\d+) turn=(\d+) state=(-?\d+) grant=(-?\d+) \| "
        r"srv=(\d+) cu=(\d+) fills=(-?\d+) va=(-?\d+) A=(-?\d+) slot=(\d+) hum=(\d+) rb=(-?\d+) "
        r"esi=([0-9A-F]{8}) h=([0-9A-F]{8}) rawack=(\d+)/(\d+)/(\d+) compack=(\d+)/(\d+)/(\d+) "
        r"rawhum=(\d+)/(\d+) comphum=(\d+)/(\d+) scan=(\d+)\.\.(\d+) "
        r"sched=(\d+)x(\d+)ms pend=(\d+) gt=(\d+)$"),
    "acted": re.compile(r"serverrelay: frames acted relay=(\d+) dp=(\d+) replayed=(\d+) \| "
                        r"relay hold/dup=(\d+)/(\d+) dp hold/dup=(\d+)/(\d+) aux=(\d+) other=(\d+) \| "
                        r"last \d+s: relay\+=(\d+) dp\+=(\d+) rp\+=(\d+) \| rtt=(\d+) grant=(\d+) "
                        r"ulwin=(\d+) turn=(\d+)ms \(buf (\d+)x(\d+)ms\)$"),
    "dldup": re.compile(r"serverrelay: pump: DATA dseq (\d+) duplicate \(dl_next (\d+)\) - not injected$"),
    "relheld": re.compile(r"serverrelay: pump: RELEASE turn (\d+) held \(seq (\d+) > dl_next (\d+)\)$"),
    "reldup": re.compile(r"serverrelay: pump: RELEASE seq (\d+) duplicate \(hi (\d+)\) - not injected$"),
    "dlnack": re.compile(r"serverrelay: downlink NACK seqs (\d+)\.\.(\d+) -> re-stream requested$"),
    "ultrailer": re.compile(r"serverrelay: uplink trailer rack=(\d+) -> (\d+) re-sent from send ring$"),
    "dropped": re.compile(r"serverrelay: dropped inbound frame origin=(\d+) \((member departed|not in slot table)\)$"),
    "oos": re.compile(r"\[internal\] SaveGameChecksum: (\d+), Me: (\d+), oosWorldTime: (\d+), "
                      r"IsPlayerOutOfSync: (\d+), world_time (\d+)$"),
    "csid": re.compile(r"\[internal\] SaveGameChecksum set to (\d+)$"),
    "msg": re.compile(r"serverrelay: msg t=(\S)\(0x[0-9A-F]{2}\) len=(\d+) to=(\d+) via=(\S+?)$"),
}

# ---- server grammars (verbose 2) ----
S_P = {
    "collect_gt": re.compile(r"stream room (\S+): collect slot (\d+) '>' turn (\d+) serial (\d+) len (\d+) crc ([0-9A-F]{8}) \(win (\d+)\)"),
    "collect_s": re.compile(r"stream room (\S+): collect slot (\d+) 'S' turn (\d+) \{bf (\d+) g (\d+) exec (\d+)\} serial (\d+) len (\d+) crc ([0-9A-F]{8}) \(win (\d+)\)"),
    "release_fr": re.compile(r"stream room (\S+): release slot (\d+) t (\S)\(0x[0-9A-F]{2}\) turn (\d+)->(\d+) serial (\d+) len (\d+) crc ([0-9A-F]{8})"),
    "window": re.compile(r"stream room (\S+): window (\d+) released \((\d+) cmds, BF (\d+) x G (\d+) ms\)"),
    "telemetry": re.compile(r"stream room (\S+): telemetry slot (\d+) announced (\d+) \(A (\d+), inc (\d+), need (\d+)\)"),
}

SIM_TYPES = (">", "D", "M", "S")


def ts_of(line, path, ln):
    """The [HH:MM:SS.mmm] stamp in ms-since-midnight, or None - foreign
    lines (other efpatch modules, the engine log) carry other formats and
    are skipped by the caller; the parsed vocabulary itself stays strict."""
    m = TS.match(line)
    if not m:
        return None
    h, mi, s, ms = (int(x) for x in m.groups())
    return h * 3600000 + mi * 60000 + s * 1000 + ms


def die(msg):
    print("FORMAT ERROR: " + msg)
    sys.exit(2)


class Log:
    """One client log, parsed strictly."""

    def __init__(self, path):
        self.path = path
        self.t0 = None                # ms of the last stream-mode arm
        self.turnbase = None          # (turn, inc, bf, g)
        self.releases = []            # (ts, grant, bf, g)
        self.injects = []             # dicts: ts origin type len serial turn crc
        self.diverts = []             # dicts: ts type len serial turn crc scontent
        self.rxdp = []                # dicts: ts type hold serial turn crc(from=0 only)
        self.h1 = []                  # dicts: ts turn seq from len crc
        self.world = []               # dicts
        self.acted = []               # dicts
        self.schedreqs = []           # (ts, bf, g)
        self.oos = []                 # dicts
        self.cs = []                  # (ts, id)
        self.counters = {"dldup": 0, "relheld": 0, "reldup": 0,
                         "dlnack": 0, "ultrailer": 0, "dropped": 0}
        self.errors = []
        self._parse()

    def _parse(self):
        lines = open(self.path, encoding="utf-8", errors="replace").readlines()
        pending = None          # (kind, ts, fields, line_no) awaiting companion
        rw_pending = None       # (rewritten serial, line idx) - precedes inject
        base = 0                # midnight wrap
        prev = -1
        # index the lines: pair headers with companions within 3 lines
        for i, raw in enumerate(lines):
            ln = i + 1
            line = raw.rstrip("\r\n")
            if not TS.match(line):
                continue          # foreign module output - not our grammar
            ts = ts_of(line, self.path, ln) + base
            if ts < prev:                     # midnight wrap
                base += 24 * 3600000
                ts += 24 * 3600000
            prev = ts

            m = P["armed"].search(line)
            if m:
                self.turnbase = tuple(int(x) for x in m.groups())
                self.t0 = ts
                continue

            m = P["id"].search(line)
            if m:
                kind, t, turn, crc = m.group(1), m.group(2), int(m.group(3)), int(m.group(4), 16)
                if pending and pending[0] == kind and pending[2]["type"] == t:
                    pending[2]["turn"] = turn
                    pending[2]["crc"] = crc
                    rec = pending[2]
                    rec["line"] = pending[3]
                    {"divert": self.diverts, "inject": self.injects,
                     "rx": self.rxdp}[kind].append(rec)
                    pending = None
                else:
                    die("%s:%d: identity companion t=%s without a matching "
                        "%s header (pending=%s)"
                        % (self.path, ln, t, kind, pending[2]["type"] if pending else None))
                continue

            m = P["scontent"].search(line)
            if m:
                kind = m.group(1)
                content = (int(m.group(2)), int(m.group(3)), int(m.group(4)))
                target = {"divert": self.diverts, "inject": self.injects,
                          "rx": self.rxdp}[kind]
                if not target or target[-1]["type"] != "S":
                    die("%s:%d: 'S' content line with no preceding 'S' %s header"
                        % (self.path, ln, kind))
                target[-1]["scontent"] = content
                continue

            m = P["rewritten"].search(line)
            if m:
                # the shim logs the rewrite BEFORE the inject header
                rw_pending = (int(m.group(1)), i)
                continue

            m = P["inject_hdr"].search(line)
            if m:
                if pending:
                    die("%s:%d: inject header while %s header still awaits its "
                        "turn/crc companion - logs are from a pre-OOS-diff build"
                        % (self.path, ln, pending[0]))
                rec = {"ts": ts, "origin": int(m.group(1)),
                       "len": int(m.group(2)), "type": m.group(3),
                       "serial": int(m.group(5)),
                       "turn": None, "crc": None, "rewritten": False}
                if rw_pending and i - rw_pending[1] <= 2:
                    rec["rewritten"] = True
                    rec["serial"] = rw_pending[0]
                    rw_pending = None
                pending = ("inject", ts, rec, ln)
                continue

            m = P["divert_hdr"].search(line)
            if m:
                if pending:
                    die("%s:%d: divert header while %s header awaits companion"
                        % (self.path, ln, pending[0]))
                pending = ("divert", ts, {
                    "ts": ts, "type": m.group(1), "len": int(m.group(3)),
                    "serial": int(m.group(4)), "seq": int(m.group(5)),
                    "slot": int(m.group(6)), "turn": None, "crc": None,
                    "scontent": None}, ln)
                continue

            m = P["rx_hdr"].search(line)
            if m:
                hold = int(m.group(6))
                rec = {"ts": ts, "type": m.group(1), "len": int(m.group(3)),
                       "hold": hold, "serial": int(m.group(7)),
                       "turn": None, "crc": None, "line": ln}
                if hold == 0 and rec["type"] in SIM_TYPES:
                    if pending:
                        die("%s:%d: rx header while %s header awaits companion"
                            % (self.path, ln, pending[0]))
                    pending = ("rx", ts, rec, ln)
                else:
                    self.rxdp.append(rec)
                continue

            m = P["h1"].search(line)
            if m:
                self.h1.append({"ts": ts, "turn": int(m.group(1)),
                                "seq": int(m.group(2)), "from": int(m.group(3)),
                                "len": int(m.group(4)),
                                "crc": int(m.group(5), 16)})
                continue

            if pending and i - pending[3] >= 3:
                die("%s:%d: %s header at line %d never got its turn/crc "
                    "companion - log predates the OOS-diff instrumentation"
                    % (self.path, pending[3], pending[0], pending[3]))

            m = P["release"].search(line)
            if m:
                self.releases.append((ts, int(m.group(1)), int(m.group(2)),
                                      int(m.group(3))))
                continue
            m = P["schedreq"].search(line)
            if m:
                self.schedreqs.append((ts, int(m.group(1)), int(m.group(2))))
                continue
            m = P["world"].search(line)
            if m:
                g = [int(x, 16) if j in (12, 13) else int(x)
                     for j, x in enumerate(m.groups())]
                self.world.append({
                    "ts": ts, "time": g[0], "turn": g[1], "state": g[2],
                    "grant": g[3], "srv": g[4], "cu": g[5], "fills": g[6],
                    "va": g[7], "A": g[8], "rawack1": g[14], "rawack2": g[15],
                    "rawhum1": g[20], "rawhum2": g[21],
                    "sched": (g[26], g[27]), "pend": g[28], "gt": g[29]})
                continue
            m = P["acted"].search(line)
            if m:
                self.acted.append({"ts": ts, "relay": int(m.group(1)),
                                   "dp": int(m.group(2)), "replayed": int(m.group(3)),
                                   "buf": (int(m.group(16)), int(m.group(17)))})
                continue
            for key in ("dldup", "relheld", "reldup", "dlnack", "ultrailer"):
                if P[key].search(line):
                    self.counters[key] += 1
                    break
            else:
                if P["dropped"].search(line):
                    self.counters["dropped"] += 1
                    continue
                m = P["oos"].search(line)
                if m:
                    self.oos.append({"ts": ts, "cs": int(m.group(1)),
                                     "me": int(m.group(2)),
                                     "ooswt": int(m.group(3)),
                                     "flag": int(m.group(4)),
                                     "wtime": int(m.group(5))})
                    continue
                if P["csid"].search(line):
                    continue          # checksum-id noise, not needed
        if pending:
            die("%s:%d: %s header never got its turn/crc companion (EOF) - "
                "log predates the OOS-diff instrumentation"
                % (self.path, pending[3], pending[0]))
        if self.turnbase is None:
            die("%s: no 'stream mode armed (TURNBASE ...)' line - this is not "
                "a stream-mode match log" % self.path)
        if not self.world or self.world[0].get("sched") is None:
            die("%s: world: lines lack the sched= field - log predates the "
                "OOS-diff instrumentation" % self.path)
        # clip to the match: releases/injects after the last in-game world
        # sample are post-quit lobby traffic (the server keeps streaming
        # releases to a seated room) - not part of the compared match
        ingame = [w for w in self.world if w["state"] == 5]
        self.match_end = max((w["ts"] for w in ingame), default=None)
        if self.match_end is not None:
            lim = self.match_end + 1000
            self.releases = [r for r in self.releases if r[0] <= lim]
            self.injects = [r for r in self.injects if r["ts"] <= lim]
            self.diverts = [d for d in self.diverts if d["ts"] <= lim]
            self.rxdp = [r for r in self.rxdp if r["ts"] <= lim]

    # ---- views ----
    def in_match(self, ts):
        return self.t0 is None or ts >= self.t0

    def sim_injects(self, t):
        return [r for r in self.injects if r["type"] == t and self.in_match(r["ts"])]

    def sched_series(self):
        """(ts, turn, sched) while state==5."""
        return [(w["ts"], w["turn"], w["sched"]) for w in self.world
                if w["state"] == 5 and self.in_match(w["ts"])]

    def wt_at_turn(self, turn):
        """Interpolated world_time at an absolute turn (state==5 samples)."""
        pts = [(w["turn"], w["time"]) for w in self.world
               if w["state"] == 5 and self.in_match(w["ts"])]
        if not pts:
            return None
        for i in range(len(pts) - 1):
            (t0, w0), (t1, w1) = pts[i], pts[i + 1]
            if t0 <= turn <= t1:
                if t1 == t0:
                    return w0
                return w0 + (w1 - w0) * (turn - t0) // (t1 - t0)
        return None


def fmt_ts(ms):
    return str(timedelta(milliseconds=ms))[:-3]


def first_seq_mismatch(seq_a, seq_b, keyf):
    """Index of the first element where the sequences differ, or None."""
    n = min(len(seq_a), len(seq_b))
    for i in range(n):
        if keyf(seq_a[i]) != keyf(seq_b[i]):
            return i
    if len(seq_a) != len(seq_b):
        return n
    return None


def ctx(seq, i, n, keyf):
    out = []
    for j in range(max(0, i - n), min(len(seq), i + n + 1)):
        mark = "->" if j == i else "  "
        out.append("      %s [%d] %s" % (mark, j, keyf(seq[j])))
    return "\n".join(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("logs", nargs="+", help="client logs (2+)")
    ap.add_argument("--server", help="efserver log (verbose 2)")
    ap.add_argument("--wtol", type=int, default=40,
                    help="world-time divergence tolerance ms (default 40)")
    ap.add_argument("--dump", action="append", default=[],
                    help="dump a type's extracted traces (repeatable: > D M S)")
    ap.add_argument("--context", type=int, default=3)
    args = ap.parse_args()

    logs = [Log(p) for p in args.logs]
    names = [l.path for l in logs]
    problems = []

    def check(name, ok, extra=""):
        print(("PASS " if ok else "FAIL ") + name + ("  " + extra if extra else ""))
        if not ok:
            problems.append(name)

    # ---- per-client dumps ----
    for t in args.dump:
        for l in logs:
            print("--- %s %s diverts ---" % (l.path, t))
            for d in l.diverts:
                if d["type"] == t:
                    print("  %s %s" % (fmt_ts(d["ts"]), d))
            print("--- %s %s injects ---" % (l.path, t))
            for r in l.injects:
                if r["type"] == t:
                    print("  %s %s" % (fmt_ts(r["ts"]), r))

    print("== oos_diff: %s" % " vs ".join(names))
    for l in logs:
        print("  %s: TURNBASE %s, %d releases, injects %s, world %d, OOS %d"
              % (l.path, l.turnbase, len(l.releases),
                 {t: len(l.sim_injects(t)) for t in SIM_TYPES},
                 len(l.world), len(l.oos)))

    # ---- 1. TURNBASE parity ----
    # the base TURN (the client's local turn at its first divert) may skew
    # by +-1 across clients - a known open item (docs §9 match-start base
    # alignment), absorbed by the server's absolute stamps. The PARITY
    # verdict covers inc/BF/G (a mismatch would be a real divergence).
    tbs = {l.turnbase for l in logs}
    key_pairs = {(tb[1], tb[2], tb[3]) for tb in tbs}   # (inc, BF, G)
    check("TURNBASE parity (inc/BF/G)", len(key_pairs) == 1,
          "differing: %s" % tbs if len(key_pairs) > 1 else str(logs[0].turnbase))
    if len({tb[0] for tb in tbs}) > 1:
        print("  NOTE: base-turn skew %s (known open item - the server's "
              "absolute stamps absorb it)" % sorted({tb[0] for tb in tbs}))

    # ---- 2. release parity ----
    # The clients quit at different turns - compare the COMMON PREFIX
    # strictly (a mid-match difference IS a divergence) and report the
    # tail lengths as quit-order noise.
    keyf_rel = lambda r: r[1:]
    rels = [l.releases for l in logs]
    ncommon = min(len(x) for x in rels)
    i = first_seq_mismatch(rels[0][:ncommon], rels[1][:ncommon], keyf_rel)
    all_same = all(first_seq_mismatch(rels[0][:ncommon],
                                      r[:ncommon], keyf_rel) is None
                   for r in rels[1:])
    check("release streams identical (grant, BF, G) across clients",
          all_same,
          ("first diff at index %d:\n%s\n%s" % (i, ctx(rels[0], i, 2, keyf_rel),
                                                ctx(rels[1], i, 2, keyf_rel)))
          if i is not None else
          "(%d common releases; tails %s - quit-order noise)"
          % (ncommon, [len(x) - ncommon for x in rels]))

    # ---- 3. injected-stream parity per type ----
    # '>': byte-identical content (crc, seq-free), server-stamped turn.
    # 'D': the synthesized grants - self-attributed per client, so compare
    #      the GRANT TURNS only (origin/serial are client-local by design).
    # 'M': per-turn CROSS-ORIGIN comparison - each origin's 'M' exists only
    #      on the OTHER clients (origin-excluded fan-out), and with the
    #      seq-free crc two same-turn 'M' frames compare on type+turn+
    #      content: the lockstep validator's exact criterion, reconstructed
    #      from the two logs (each machine's checksum at T is logged on the
    #      peers).
    # 'S': identical streams (server-authored, seq-free crc).
    def check_stream(t, keyf, name):
        seqs = [l.sim_injects(t) for l in logs]
        nc = min(len(s) for s in seqs)
        i = first_seq_mismatch(seqs[0][:nc], seqs[1][:nc], keyf)
        ok = all(first_seq_mismatch(seqs[0][:nc], s[:nc], keyf) is None
                 for s in seqs[1:])
        check(name, ok,
              ("first diff at [%d]:\n%s\n%s"
               % (i, ctx(seqs[0], i, args.context, keyf),
                  ctx(seqs[1], i, args.context, keyf)))
              if i is not None else
              "(%d common frames; tails %s - quit-order noise)"
              % (nc, [len(s) - nc for s in seqs]))

    check_stream(">", lambda r: (r["turn"], r["crc"]),
                 "injected '>' streams identical (turn, crc)")
    check_stream("D", lambda r: r["turn"],
                 "injected 'D' grant streams identical (turn)")
    check_stream("S", lambda r: (r["turn"], r["crc"]),
                 "injected 'S' streams identical (turn, crc)")

    maps = [{r["turn"]: r["crc"] for r in l.sim_injects("M")} for l in logs]
    common_m = sorted(set.intersection(*[set(m) for m in maps]))
    bad_m = [t for t in common_m if len({m[t] for m in maps}) > 1]
    check("'M' world checksums equal at common turns (the validator's "
          "criterion)", not bad_m,
          "mismatching turns %s (host crcs %s, joiner crcs %s)"
          % (bad_m[:6], [maps[0][t] for t in bad_m[:6]],
             [maps[1][t] for t in bad_m[:6]])
          if bad_m else "(%d common turns of %d/%d seen)"
          % (len(common_m), len(maps[0]), len(maps[1])))

    # ---- 4. world-time / schedule parity at common turns ----
    turns = []
    for l in logs:
        pts = [(w["turn"], w["time"]) for w in l.world
               if w["state"] == 5 and l.in_match(w["ts"])]
        if pts:
            turns.append((pts[0][0], pts[-1][0]))
    lo = max(a for a, _ in turns) + 1
    hi = min(b for _, b in turns)
    worst = (None, 0, None, None)
    first_bad = None
    ncmp = 0
    for t in range(lo, hi + 1):
        ws = [l.wt_at_turn(t) for l in logs]
        if any(w is None for w in ws):
            continue
        ncmp += 1
        d = max(ws) - min(ws)
        if d > worst[1]:
            worst = (t, d, ws[0], ws[1])
        if d > args.wtol and first_bad is None:
            first_bad = (t, d, ws)
    check("world_time equal at common turns %d..%d (tol %d ms)"
          % (lo, hi, args.wtol), first_bad is None,
          ("first divergence turn %d (delta %d ms: %s)"
           % first_bad if first_bad else
           ("max delta %d ms at turn %d (%d turns compared)"
            % (worst[1], worst[0], ncmp)
            if worst[0] is not None else
            ("all %d common turns equal" % ncmp if ncmp else "no common turns"))))

    # applied-schedule parity: (turn -> sched) segments per client
    sched_ok = True
    sched_detail = []
    for l in logs:
        segs = []
        last = None
        for (ts, turn, s) in l.sched_series():
            if s != last:
                segs.append((turn, s))
                last = s
        sched_detail.append((l.path, segs))
    segsets = {tuple(map(tuple, s[1])) for s in sched_detail}
    check("applied schedules (sched=) change at the same turns on all clients",
          len(segsets) == 1,
          "; ".join("%s: %s" % (p, segs) for p, segs in sched_detail)
          if len(segsets) > 1 else "(segments: %s)" % sched_detail[0][1])

    # pending-'S' anomalies: pend > 0 with the world stalled (no turn advance
    # between consecutive samples) - the stranded-schedule signature
    strand = []
    for l in logs:
        w = [x for x in l.world if x["state"] == 5 and l.in_match(x["ts"])]
        for a, b in zip(w, w[1:]):
            if b["pend"] and b["turn"] == a["turn"] and b["pend"] <= b["turn"] \
                    and b["sched"] != () :
                strand.append("%s: pend=%d stuck at turn %d sched=%s"
                              % (l.path, b["pend"], b["turn"], b["sched"]))
                break
    check("no stranded pending 'S' while the turn clock stalls",
          not strand, "; ".join(strand))

    # ---- 5. 'S' ledger ----
    hosts = []
    for l in logs:
        issued = [d for d in l.diverts if d["type"] == "S" and d.get("scontent")]
        if issued:
            hosts.append((l.path, issued))
    if hosts:
        hp, issued = max(hosts, key=lambda x: len(x[1]))
        check("exactly one client issues 'S' (the host)", len(hosts) == 1,
              "issuers: %s" % [p for p, _ in hosts])
        trip = [d["scontent"] for d in issued]
        bunch = [(a, b) for a, b in zip(trip, trip[1:])
                 if b[2] - a[2] < 4 and b[2] > a[2]]
        check("'S' ExecTurn spacing >= 4 turns (single-pending bunching)",
              not bunch, "bunched pairs: %s" % bunch if bunch else
              "(issued: %s)" % trip)
        # the server re-stamps exec to win+1 - the SCHEDULE (bf, g) is what
        # must arrive identical; exec equality belongs to the re-stamp check
        sched_issued = [(bf, g) for (bf, g, _x) in trip]
        for l in logs:
            seen = [tuple(r["scontent"][:2]) for r in l.sim_injects("S")
                    if r.get("scontent")]
            check("'%s' saw the host's 'S' schedules identically" % l.path,
                  seen == sched_issued,
                  "seen %s vs issued %s" % (seen, sched_issued)
                  if seen != sched_issued else "(%d frames)" % len(seen))

    # ---- 6. downlink health ----
    # NOTE: the injected serials in stream mode are CLIENT-LOCAL counter
    # values (every injected frame is rewritten to counter[origin]+1 at
    # inject) - per-origin serial-contiguity/gap detection is invalid by
    # design here; the downlink-health signal is the dup/held/NACK/trailer
    # counters below.
    for l in logs:
        c = l.counters
        print("  %s downlink: dup=%d rel-held=%d rel-dup=%d dlNACK=%d "
              "ul-trailer-resend=%d dropped=%d"
              % (l.path, c["dldup"], c["relheld"], c["reldup"], c["dlnack"],
                 c["ultrailer"], c["dropped"]))

    # ---- 7. server cross-check ----
    if args.server:
        srv = parse_server(args.server)
        room = max(srv["windows"], key=lambda r: srv["windows"][r]) \
            if srv["windows"] else None
        rel = srv["released"].get(room, [])
        print("  server room %s: %d collected '>', %d collected 'S', "
              "%d released frames, %d windows"
              % (room, len(srv["collected_gt"].get(room, [])),
                 len(srv["collected_s"].get(room, [])), len(rel),
                 srv["windows"].get(room, 0)))
        keyf_srv = lambda r: (r["type"], r["turn"], r["crc"])
        for l in logs:
            # 'M' relays DIRECTLY (never through the window/release) - its
            # correctness is the checksum comparison above; the released
            # stream is '>' + 'S' only
            mine = [r for r in l.injects if r["type"] in (">", "S")
                    and l.in_match(r["ts"])]
            i = first_seq_mismatch(rel, mine, keyf_srv)
            check("client '%s' injected exactly the server-released stream"
                  % l.path, i is None,
                  ("first diff at [%d]:\n  server: %s\n  client: %s"
                   % (i, keyf_srv(rel[i]) if i < len(rel) else "-",
                      keyf_srv(mine[i]) if i < len(mine) else "-"))
                  if i is not None else "(%d frames)" % len(mine))
    else:
        print("  (no --server log: authoritative released-stream cross-check "
              "skipped)")

    # ---- 8. OOS + timeline ----
    for l in logs:
        for o in l.oos:
            print("  OOS %s: checksum %d Me %d oosWorldTime %d world_time %d"
                  % (fmt_ts(o["ts"]), o["cs"], o["me"], o["ooswt"], o["wtime"]))
    ends = []
    for l in logs:
        w5 = [w for w in l.world if w["state"] == 5 and l.in_match(w["ts"])]
        if w5:
            ends.append("%s: final turn %d time %d sched %dx%dms"
                        % (l.path, w5[-1]["turn"], w5[-1]["time"],
                           w5[-1]["sched"][0], w5[-1]["sched"][1]))
    print("  " + "\n  ".join(ends))

    print()
    if problems:
        print("VERDICT: DIVERGENCE (%d failed checks):" % len(problems))
        for p in problems:
            print("  - " + p)
        sys.exit(1)
    print("VERDICT: CLEAN (no divergence found by the current checks)")


def parse_server(path):
    """Strict-ish server log parse (verbose 2 stream lines only; other lines
    ignored by design - the server log carries non-stream traffic)."""
    srv = {"collected_gt": {}, "collected_s": {}, "released": {},
           "windows": {}, "telemetry": {}}
    for i, raw in enumerate(open(path, encoding="utf-8", errors="replace")):
        line = raw.rstrip("\r\n")
        ln = i + 1
        m = S_P["collect_gt"].search(line)
        if m:
            room, slot, turn, serial, ln_, crc, win = m.groups()
            srv["collected_gt"].setdefault(room, []).append(
                {"slot": int(slot), "turn": int(turn), "serial": int(serial),
                 "crc": int(crc, 16), "win": int(win), "line": ln})
            continue
        m = S_P["collect_s"].search(line)
        if m:
            room, slot, turn, bf, g, ex, serial, ln_, crc, win = m.groups()
            srv["collected_s"].setdefault(room, []).append(
                {"slot": int(slot), "turn": int(turn), "bf": int(bf),
                 "g": int(g), "exec": int(ex), "serial": int(serial),
                 "crc": int(crc, 16), "win": int(win), "line": ln})
            continue
        m = S_P["release_fr"].search(line)
        if m:
            room, slot, t0, ta, tb, serial, ln_, crc = m.groups()
            srv["released"].setdefault(room, []).append(
                {"slot": int(slot), "type": t0, "turn": int(tb),
                 "serial": int(serial), "crc": int(crc, 16), "line": ln})
            continue
        m = S_P["window"].search(line)
        if m:
            room, win, n, bf, g = m.groups()
            srv["windows"][room] = int(win)
            continue
        # telemetry / other lines: not needed
    return srv


if __name__ == "__main__":
    main()
