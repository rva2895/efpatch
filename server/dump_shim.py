#!/usr/bin/env python3
"""Dump ALL per-frame routing lines from the two newest shim logs."""
import glob
import os
import re
import sys

sys.stdout.reconfigure(errors="replace")

gamedir = r"C:\Games\Star Wars Galactic Battlegrounds\Game\Logs"
logs = sorted(glob.glob(os.path.join(gamedir, "efpatch_*.log")), key=os.path.getmtime)[-2:]

pat = re.compile(r"(divert type0|inject slot|send type0|msg t=|divert skip|out queue full|recv error)")
WHYS = ("aux-type", "session-inactive", "divert-refused", "oversize", "degenerate")

for path in logs:
    print("=" * 20, os.path.basename(path))
    routes = {"SERVER": 0, "DP": 0}
    first = last = None
    lines = 0
    with open(path, encoding="utf-8", errors="replace") as fp:
        for line in fp:
            if "serverrelay: installed" in line or "serverrelay: joined" in line:
                print("  *", line.split("] ", 1)[-1].strip()[:130])
                continue
            m = pat.search(line)
            if not m:
                continue
            lines += 1
            ts = line.split("]")[0].lstrip("[").strip()
            tail = line.split("] ", 1)[-1].strip()
            if "via=SERVER" in tail:
                routes["SERVER"] += 1
            elif "via=DP" in tail:
                routes["DP"] += 1
            if "inject slot" in tail or (tail.rstrip().endswith(WHYS)):
                print(f"  {ts} {tail[:130]}")
            if first is None:
                first = (ts, tail)
            last = (ts, tail)
    print(f"  traced frames: {lines}, routes: {routes}")
    if first:
        print(f"  first: {first[0]} {first[1][:120]}")
    print(f"  last : {last[0] if last else '-'} {last[1][:120] if last else ''}")
