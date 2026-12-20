#!/usr/bin/env python3
"""Classify, per frame serial, which path delivered the lockstep data.

Parses shim logs (Game\\Logs\\efpatch_*.log) from a session that ran the
RESEND observability seams (serverrelay.cpp R1/R2) and answers the question:
for each GTD frame serial, was it delivered by the RELAY (inject origin=N
serial=S) or by the engine's DP RESEND recovery (an rx line with no inject +
the peer's RESEND txrpl), and did the world keep advancing through it.

Event vocabulary (all prefixed "serverrelay:" in the log; message type is
always written t=X(0xNN) - char first, hex companion):
  divert t=X(0xNN) len=L serial=S       H1 divert decision (sender, with serial)
  msg t=X len=L to=P via=SERVER|DP      H1 routing decision incl. passthrough
  RESENDER store serial=S               H4: S stored in the repair store (sender)
  inject origin=N t=X(0xNN) serial=S    RELAY-delivered S (receiver, shim pump)
  rx t=X(0xNN) len=L from=F recv=R hold=H serial=S
                                        engine-native delivery: hold=0 fresh
                                        (DP mesh incl. RESEND-recovered frames),
                                        hold=1 hold-ring replay (network4)
  RESEND txreq-hit serial=S to=N: store hit|store miss
                                        a repair pull arrived; hit = the stored
                                        copy of S re-sent DP-direct (network14),
                                        miss = S not in the store yet (the pull
                                        pointed past the send pointer - no copy)
  world: time=T turn=U state=S          1 Hz world health trace

Per-serial verdicts (lockstep types '>' 'D' 'M'):
  relay       inject seen                          - the healthy path
  relay-hold  inject seen + rx hold=1 of the same serial
              - delivered by the relay while a gap was open, executed via the
                hold-ring replay after the gap filled
  dp-recover  no inject, rx hold=0 seen            - DP RESEND recovery
              (cross-check: a txrpl for the serial in the PEER's log)
  missing     no inject, no rx                     - never arrived in the window
Aux types (anything else) arrive over the DP mesh by design; rx-hold0 for them
is normal and not a recovery.

Usage:
  python trace_paths.py                # the two newest logs (sender+receiver)
  python trace_paths.py LOG [LOG ...]  # explicit logs

NOTE: logs from builds before 2026-12-20 wrote the type as `type0=NN` (hex,
no char); this tool only parses the standardized t=X(0xNN) format.
"""
import glob
import os
import re
import sys

sys.stdout.reconfigure(errors="replace")

gamedir = r"C:\Games\Star Wars Galactic Battlegrounds\Game\Logs"
LOCKSTEP_TYPES = {'>', 'D', 'M'}

RE_INJECT = re.compile(r"inject origin=(\d+) len=(\d+) t=(.)\(0x[0-9A-F]+\) serial=(\d+)")
RE_RX     = re.compile(r"rx t=(.)\(0x[0-9A-F]+\) len=(\d+) from=([0-9A-F]+) recv=([0-9A-F]+) hold=(\d) serial=(\d+)")
RE_TXRPL  = re.compile(r"RESEND txreq-hit serial=(\d+) to=(\d+): (store hit|store miss)")
RE_STORE  = re.compile(r"RESENDER store serial=(\d+)")
RE_WORLD  = re.compile(r"world: time=(\d+) turn=(\d+) state=(-?\d+)")
RE_VIA    = re.compile(r"msg t=(.)\(0x[0-9A-F]+\) len=(\d+) to=(\d+) via=(SERVER|DP)(.*)")
RE_TS     = re.compile(r"^\[(\d+):(\d+):(\d+)\.(\d+)\]")


def ts_of(line):
    m = RE_TS.match(line)
    if not m:
        return None
    h, mnt, s, ms = (int(x) for x in m.groups())
    return h * 3600 + mnt * 60 + s + ms / 1000.0


def parse(path):
    ev = {
        "inject": {},      # serial -> [type0, ts]
        "rx0": {},         # serial -> [type0, ts]  (hold=0, fresh)
        "rx1": {},         # serial -> [type0, ts]  (hold=1, ring replay)
        "txrpl": [],       # (serial, to, ts, "store hit"/"store miss")
        "store": {},       # serial -> ts (we SENT it; sender view)
        "via": {"SERVER": 0, "DP": 0},
        "world": [],       # (ts, time, turn, state)
        "warn": [],        # notable lines (watchdog, DP fallback, server lost)
    }
    with open(path, encoding="utf-8", errors="replace") as fp:
        for line in fp:
            if "serverrelay:" not in line:
                continue
            ts = ts_of(line)
            body = line.split("serverrelay:", 1)[1].strip()
            m = RE_INJECT.search(body)
            if m:
                ev["inject"].setdefault(int(m.group(4)), [m.group(3), ts])
                continue
            m = RE_RX.search(body)
            if m:
                kind = "rx0" if m.group(5) == "0" else "rx1"
                ev[kind].setdefault(int(m.group(6)), [m.group(1), ts])
                continue
            m = RE_TXRPL.search(body)
            if m:
                ev["txrpl"].append((int(m.group(1)), int(m.group(2)), ts,
                                    m.group(3)))
                continue
            m = RE_STORE.search(body)
            if m:
                ev["store"].setdefault(int(m.group(1)), ts)
                continue
            m = RE_WORLD.search(body)
            if m:
                ev["world"].append((ts, int(m.group(1)), int(m.group(2)),
                                    int(m.group(3))))
                continue
            m = RE_VIA.search(body)
            if m:
                ev["via"][m.group(4)] += 1
                continue
            if ("WATCHDOG" in body or "DP fallback" in body
                    or "server lost" in body or "pump stalled" in body):
                ev["warn"].append((ts, body))
    return ev


def classify(ev):
    """Per-serial delivery verdicts (receiver view)."""
    verdicts = {}
    keys = set(ev["inject"]) | set(ev["rx0"]) | set(ev["rx1"])
    for s in sorted(keys):
        it0 = ev["inject"].get(s, [None])[0]
        r0 = ev["rx0"].get(s)
        r1 = ev["rx1"].get(s)
        t0 = (it0 if it0 is not None else
              (r0[0] if r0 else (r1[0] if r1 else None)))
        lockstep = t0 in LOCKSTEP_TYPES
        if s in ev["inject"]:
            verdicts[s] = "relay-hold" if r1 else "relay"
        elif lockstep:
            verdicts[s] = "dp-recover" if r0 else "missing"
        else:
            # aux types ride the DP mesh by design
            verdicts[s] = "aux-native" if r0 else "aux-held"
    return verdicts


def world_report(ev):
    w = ev["world"]
    if not w:
        return "  world: no world: trace lines (verbose build required)\n"
    out = [f"  world: {len(w)} samples, time {w[0][1]} -> {w[-1][1]}, "
           f"turn {w[0][2]} -> {w[-1][2]}, final state {w[-1][3]}\n"]
    stalls = []
    for a, b in zip(w, w[1:]):
        dt = b[0] - a[0]
        if dt >= 3.0:
            stalls.append(f"    stall {dt:.1f}s: world_time {a[1]} -> {b[1]} "
                          f"(turn {a[2]} -> {b[2]})\n")
    if stalls:
        out.append("  world stalls >= 3s:\n" + "".join(stalls))
    return "".join(out)


def report(path):
    ev = parse(path)
    v = classify(ev)
    counts = {}
    for verdict in v.values():
        counts[verdict] = counts.get(verdict, 0) + 1
    name = os.path.basename(path)
    print("=" * 72)
    print(f"{name}")
    print(f"  routing: via=SERVER {ev['via']['SERVER']}, via=DP {ev['via']['DP']}"
          f" | sent+stored {len(ev['store'])} frames"
          f" | relay-injected {len(ev['inject'])} serials"
          f" | rx fresh {len(ev['rx0'])}, ring-replayed {len(ev['rx1'])}")
    if ev["txrpl"]:
        hits = [x for x in ev["txrpl"] if x[3] == "store hit"]
        miss = [x for x in ev["txrpl"] if x[3] != "store hit"]
        print(f"  repair pulls: {len(ev['txrpl'])} total - {len(hits)} store HIT "
              f"(copy re-sent DP-direct, {len(set(x[0] for x in hits))} distinct "
              f"serials), {len(miss)} store MISS (pull pointed at a serial not "
              f"sent yet - counter outran the send pointer; no copy went out)")
        for s, to, ts, kind in hits[:6]:
            print(f"  txrpl hit: serial={s} to={to}")
        if len(hits) > 6:
            print(f"  ... {len(hits) - 6} more hits")
    for ts, line in ev["warn"][:6]:
        print(f"  !! {line[:110]}")
    if not v:
        print("  no per-serial delivery data (loss-free session, or a "
              "non-verbose DLL without the R-seams)")
    else:
        print(f"  per-serial verdicts: {len(v)} serials: {counts}")
        shown = 0
        for s, verdict in v.items():
            if verdict in ("relay", "aux-native"):
                continue                       # the boring healthy paths
            t0 = (ev["inject"].get(s) or ev["rx0"].get(s) or ev["rx1"].get(s))
            when = t0[1] if t0 else None
            print(f"    serial={s}: {verdict} t={t0[0] if t0 else '?'}"
                  + (f" at {when:.1f}" if when is not None else ""))
            shown += 1
            if shown >= 24:
                print("    ...")
                break
    print(world_report(ev), end="")


def main():
    args = sys.argv[1:]
    if not args:
        logs = sorted(glob.glob(os.path.join(gamedir, "efpatch_*.log")),
                      key=os.path.getmtime)[-2:]
    else:
        logs = args
    if not logs:
        print("no logs found", file=sys.stderr)
        return 1
    for path in logs:
        report(path)
    print("=" * 72)
    print("verdict legend (lockstep types '>' D M): relay = RELAY-delivered "
          "(inject trace) | relay-hold = relay-delivered behind a gap,\n"
    f"  executed via the hold-ring replay (rx hold=1) | dp-recover = no "
    f"inject: the engine's DP RESEND recovery delivered it (rx hold=0;\n"
    f"  cross-check a RESEND txrpl for the serial in the peer's log) | "
    f"missing = never arrived in the window. aux-* = non-lockstep types,\n"
    f"  DP-native by design.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
