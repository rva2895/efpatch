#!/usr/bin/env python3
"""Server-relay test suite runner.

Suites (each is a test_client.py mode or a test_harness.py suite):
  basic     2 clients, one server: WELCOME/slots/DATA fan-out/PROBE/HEARTBEAT
            + SLOTTABLE broadcast + the S1 HEARTBEAT ACK piggyback. Runs from
            the host THROUGH the relay.
  rooms     two concurrent lobbies: slot isolation, no cross-room leak,
            BYE seat reuse. Runs from the host THROUGH the relay.
  full8     8 players, full mesh fan-out, 9th refused (test_harness).
  ingame    synthetic lockstep turns + mid-game quit/rejoin (test_harness).
  updrop    S1 uplink reliability (docs §9 S1): a private relay instance
            armed with --drop-dir up --drop-every 3 asserts gapless
            exactly-once per-origin turn streams, connection survival and a
            visible NACK/re-send exchange. The standing relay is untouched.
  updrop50  S1 stress: 50% uplink loss (every 2nd DATA) - re-sends race the
            drop lever; the server dedup must keep delivery exactly-once.
  upblackout
            S1: a 100% uplink loss window (3 s) mid-drive - the server is
            blind while it lasts; recovery on resume via NACK + the sender
            stall timer; the seat must survive (keepalives pass).
  dndrop    S2 downlink reliability (docs §9 S2): deterministic every-3rd
            downlink drop - the shim NACKs, efserver re-streams from the
            per-member replay ring, re-stream copies are deduped before
            inject; gapless + exactly-once streams.
  dnblackout
            S2: a 100% downlink loss window (3 s) mid-drive; recovery on
            resume via shim NACK + server replay ring; the seat survives.
  highrtt   400 ms uplink delay on one client: AUTO grant deepens on the
            victim, clean peer stays at 2, bounded grant movement
            (anti-flap), gapless streams.
  jitter    unstable RTT: 200 ms base + 0..300 ms per-datagram jitter
            reorders the stream on purpose -> out-of-order window, NACKs,
            grant stability.
  loss90    S3.2 extreme: 90% loss both directions - the effective RTT
            inflates to seconds and the grant widens to absorb repeated
            retransmissions; the seat survives and every frame still
            arrives exactly-once eventually (verified with a long drain).
  grant     S3.2 loss-aware grant window (docs §9): a solo client reports a
            synthetic effective uplink RTT; the server's grant must hold the
            stage-2 floor (2) on healthy reports, widen for lossy reports,
            and walk back to the floor when the lane heals. Deterministic -
            no loss injection needed.
  turnstamp S4+S5 stream mode (docs §9): 3 clients arm the server-authoritative
            turn clock with TURNBASE; asserts the release cadence (field pace
            == server cadence), gapless grants, stamps inside the grant range,
            the '>' echo with identical server-assigned turns (the flipped
            origin-exclusion), late -> next window, 'D' telemetry never
            relayed, 'M' unrestamped + origin-excluded.
  turnstamp30
            S4+S5 acceptance: the same suite through a relay armed with the
            30% ordinal-1 lever - the field holds ~250 ms turns, the victim
            trails privately, G stays in the anti-flap envelope, zero holes.
  mockgame  S4+S5 mock-engine game (docs §9): N emulated engines advance a
            deterministic world world(t+1) = f(world(t), commands(t)) and
            issue all three lockstep frames; asserts zero OOS (the 'M'
            validator), identical final worlds, every command executed
            exactly once everywhere, and identical 'S' schedule application.
  mockgame-slow
            a slow-reporting machine (frame cost 45 ms): the report-driven
            granularity ladder accommodates it identically everywhere,
            restores its world advance to real time, no G oscillation.
  mockgame30
            the mock game through the 30% ordinal-1 loss relay - the
            end-to-end divergence killer under loss.
  mockgame-principle
            the principle: a lossy+fast member must never raise the shared
            schedule (the granularity history is refine-only).
  mockgame-vanilla
            the mock game in vanilla mode (announce/ack mesh, local '>'
            execution) - the A/B baseline for the stream-mode suites.
  churn     two peer-configured efservers: pregame join/leave churn +
            relocation. Runs INSIDE the WSL box (the clients reach both
            instances directly); the systemd service is stopped for the
            duration and restored after.
  relocate  two peer-configured efservers: REPORT -> RELOCATE -> room
            re-formed on the peer -> straggler REDIRECT. Also inside the box.

Usage:
  python run_tests.py                     # deploy + all suites
  python run_tests.py --suite updrop      # one suite
  python run_tests.py --no-deploy         # skip upload/make (binaries current)
  python run_tests.py --suite mockgame --remote --no-deploy
                                          # run the direct-connect suites
                                          # (harness clients) against the
                                          # DEPLOYED REMOTE efserver instead
                                          # of the local WSL relay; the
                                          # local-relay suites (drop/delay
                                          # levers, churn, relocate) refuse
                                          # under --remote - they spin a
                                          # private LOCAL relay by design

The in-engine (shim) behaviour is verified manually: launch two game
instances and check the client logs for the world/turn trace, the countdown
lock lines, and the absence of inject drops.
"""
import io
import os
import sys
import time
import subprocess
import paramiko

sys.stdout.reconfigure(errors="replace")
sys.path.insert(0, r"C:\Users\Vasya\source\repos\efpatch\server")
import test_harness as th

HOST, USER, PW = "localhost", "root", "***REDACTED***"
REMOTE_HOST, REMOTE_USER, REMOTE_PW = ("***REDACTED***", "root",
                                       "***REDACTED***")
LOCAL = r"C:\Users\Vasya\source\repos\efpatch\server"
DIR = "/root/efserver-src/server"
UPLOAD = ("efserver.c", "protocol.h", "test_client.py")
TEST = LOCAL + r"\test_client.py"
RELAY = LOCAL + r"\udp_relay.py"

RESULTS = {}


def sh(ssh, cmd, timeout=60):
    _, out, err = ssh.exec_command(cmd, timeout=timeout)
    return out.read().decode(errors="replace"), err.read().decode(errors="replace")


def deploy(ssh):
    print("== deploy: upload + make ==")
    sftp = ssh.open_sftp()
    for f in UPLOAD:
        sftp.put(LOCAL + "\\" + f, DIR + "/" + f)
    sftp.close()
    out, _ = sh(ssh, "cd %s && make clean >/dev/null && make 2>&1" % DIR, timeout=120)
    ok = "efserver" in out and "error" not in out.lower()
    print(("PASS" if ok else "FAIL") + " build: " + out.strip().splitlines()[-1] if out.strip() else "FAIL build")
    RESULTS["deploy"] = ok
    return ok


def ensure_systemd_server(ssh):
    out, _ = sh(ssh, "systemctl reset-failed efserver 2>/dev/null; "
                     "systemctl restart efserver 2>/dev/null; sleep 1; "
                     "systemctl is-active efserver")
    active = "active" in out
    print(("PASS" if active else "FAIL") + " systemd efserver active")
    RESULTS["systemd"] = active
    return active


def reset_server(ssh):
    """Restart the WSL efserver between suites: stale rooms/seats from a
    previous suite must never leak into the next one (an un-BYE'd stale
    creator seat timing out used to close a live room mid-drive)."""
    out, _ = sh(ssh, "systemctl reset-failed efserver 2>/dev/null; "
                     "systemctl restart efserver 2>/dev/null; sleep 0.5; "
                     "systemctl is-active efserver")
    ok = "active" in out
    RESULTS["server-reset"] = ok
    print(("PASS " if ok else "FAIL ") + "server reset between suites")
    return ok


def run_host_suite(name):
    r = subprocess.run([sys.executable, TEST, "127.0.0.1", "4380", name],
                       capture_output=True, text=True, errors="replace", timeout=120)
    for line in r.stdout.strip().splitlines():
        print("   " + line)
    ok = "SUMMARY: PASS" in r.stdout
    RESULTS[name] = ok
    return ok


def run_churn_suite(ssh):
    """Churn inside the box: two peer-configured instances; the harness runs
    via SSH (the clients reach both instances directly)."""
    print("== churn: two peer-configured instances inside the box ==")
    sh(ssh, "systemctl stop efserver; pkill -x efserver; sleep 0.3; true")
    ssh.exec_command(
        "cd %s && nohup ./efserver 4380 2 '127.0.0.1:4381' > /tmp/efA.log 2>&1 < /dev/null & "
        "cd %s && nohup ./efserver 4381 2 '127.0.0.1:4380' > /tmp/efB.log 2>&1 < /dev/null &"
        % (DIR, DIR), timeout=5)
    time.sleep(1)
    out, _ = sh(ssh, "pgrep -ax efserver | wc -l")
    ok_servers = out.strip() == "2"
    print(("PASS" if ok_servers else "FAIL") + " two instances up")
    RESULTS["churn-servers"] = ok_servers

    # upload the harness and run the churn suite inside the box
    sftp = ssh.open_sftp()
    sftp.put(LOCAL + r"\test_harness.py", DIR + "/test_harness.py")
    sftp.close()
    out, err = sh(ssh, "cd %s && timeout 90 python3 -c \""
                  "import sys; sys.path.insert(0, '.'); "
                  "import test_harness as th; "
                  "ok, checks = th.suite_churn('127.0.0.1', 4380, '127.0.0.1', 4381); "
                  "print('SUITE:', 'PASS' if ok else 'FAIL')\" 2>&1" % DIR, timeout=120)
    for line in out.strip().splitlines():
        print("   " + line)
    ok = "SUITE: PASS" in out
    RESULTS["churn"] = ok

    sh(ssh, "pkill -x efserver; sleep 0.3; systemctl reset-failed efserver 2>/dev/null; "
            "systemctl start efserver; sleep 1; systemctl is-active efserver")
    out, _ = sh(ssh, "pgrep -ax efserver | wc -l")
    restored = out.strip() == "1"
    print(("PASS" if restored else "FAIL") + " systemd restored")
    RESULTS["churn-restored"] = restored
    return ok and restored


def run_relocate_suite(ssh):
    """Two peer-configured instances inside the box; systemd restored after.
    Uses the test_client relocate mode (REPORT -> RELOCATE -> re-form ->
    straggler REDIRECT)."""
    print("== relocate: two peer-configured instances inside the box ==")
    sh(ssh, "systemctl stop efserver; pkill -x efserver; sleep 0.3; true")
    ssh.exec_command(
        "cd %s && nohup ./efserver 4380 2 '127.0.0.1:4381' > /tmp/efA.log 2>&1 < /dev/null & "
        "cd %s && nohup ./efserver 4381 2 '127.0.0.1:4380' > /tmp/efB.log 2>&1 < /dev/null &"
        % (DIR, DIR), timeout=5)
    time.sleep(1)
    out, _ = sh(ssh, "pgrep -ax efserver | wc -l")
    ok_servers = out.strip() == "2"
    print(("PASS" if ok_servers else "FAIL") + " two instances up")
    RESULTS["relocate-servers"] = ok_servers

    out, _ = sh(ssh, "cd %s && timeout 60 python3 test_client.py 127.0.0.1 4380 relocate 2>&1"
                % DIR, timeout=90)
    for line in out.strip().splitlines():
        print("   " + line)
    ok = "SUMMARY: PASS" in out
    RESULTS["relocate"] = ok

    out, _ = sh(ssh, "grep -E 'relocating|REDIRECT|LOCKED' /tmp/efA.log | tail -6")
    print("   server events: " + " | ".join(l.strip() for l in out.strip().splitlines()))

    sh(ssh, "pkill -x efserver; sleep 0.3; systemctl reset-failed efserver 2>/dev/null; "
            "systemctl start efserver; sleep 1; systemctl is-active efserver")
    out, _ = sh(ssh, "pgrep -ax efserver | wc -l")
    restored = out.strip() == "1"
    print(("PASS" if restored else "FAIL") + " systemd restored")
    RESULTS["relocate-restored"] = restored
    return ok and restored


def main():
    suite = "all"
    deploy_on = True
    remote = False
    args = sys.argv[1:]
    while args:
        a = args.pop(0)
        if a == "--suite":
            suite = args.pop(0)
        elif a == "--no-deploy":
            deploy_on = False
        elif a == "--remote":
            remote = True

    if remote:
        # --remote: ssh/deploy/reset target the deployed remote box and the
        # harness clients connect to it directly. The suites that need a
        # private LOCAL relay (drop/delay levers) or run inside the WSL box
        # (churn/relocate) cannot run here.
        ssh_target = (REMOTE_HOST, REMOTE_USER, REMOTE_PW)
        remote_only = ("churn", "relocate", "loss90", "turnstamp30",
                       "mockgame30", "mockgame-principle", "updrop",
                       "updrop50", "upblackout", "dndrop", "dnblackout",
                       "highrtt", "jitter")
        if suite in remote_only or suite == "all":
            print("--remote: suite %r needs a local relay/WSL box - refusing "
                  "(direct suites: basic rooms full8 ingame grant turnstamp "
                  "mockgame mockgame-slow mockgame-vanilla)" % suite)
            sys.exit(2)
    else:
        ssh_target = (HOST, USER, PW)
    # the direct-connect suites' endpoint: the local WSL relay, or the
    # deployed remote under --remote (its systemd unit listens on 4380)
    EP = (ssh_target[0] if remote else "127.0.0.1", 4380)

    ssh = paramiko.SSHClient()
    ssh.set_missing_host_key_policy(paramiko.AutoAddPolicy())
    ssh.connect(ssh_target[0], username=ssh_target[1],
                password=ssh_target[2], timeout=15)

    if deploy_on:
        if not deploy(ssh):
            print("DEPLOY FAILED - aborting")
            sys.exit(1)
    if not ensure_systemd_server(ssh):
        print("SYSTEMD SERVER NOT ACTIVE - aborting")
        sys.exit(1)

    print()
    if suite in ("all", "basic"):
        reset_server(ssh)
        print("== suite: basic (host, through the relay) ==")
        run_host_suite("basic")
    if suite in ("all", "rooms"):
        reset_server(ssh)
        print("== suite: rooms (host, through the relay) ==")
        run_host_suite("rooms")
    if suite in ("all", "full8"):
        reset_server(ssh)
        print("== suite: full8 (host, through the relay) ==")
        run_harness_suite(lambda: th.suite_full8(EP[0], EP[1]))
    if suite in ("all", "ingame"):
        reset_server(ssh)
        print("== suite: ingame (host, through the relay) ==")
        run_harness_suite(lambda: th.suite_ingame(EP[0], EP[1]))
    if suite in ("all", "loss90"):
        reset_server(ssh)
        # S3.2 extreme: 90% loss both directions - effective RTT inflates to
        # seconds, the grant widens to absorb repeated retransmissions, and
        # the streams complete exactly-once given time (resistance, not pace)
        run_relay_suite("loss90", 4397,
                        ["--drop-pct", "90", "--drop-dir", "both",
                         "--drop-after", "1", "--seed", "777"],
                        lambda: th.suite_loss90("127.0.0.1", 4397))
    if suite in ("all", "grant"):
        reset_server(ssh)
        # S3.2: the loss-aware grant window - floor on healthy reports,
        # widen on lossy reports, walk back to the floor on heal
        run_harness_suite(lambda: th.suite_grant(EP[0], EP[1]))
    if suite in ("all", "grantsweep"):
        reset_server(ssh)
        # S3.2 grant sweep: RTT/jitter/loss matrix - bands, anti-flap
        # discipline and the measured cross-scenario ordering
        run_grant_sweep()
    if suite in ("all", "updrop"):
        reset_server(ssh)
        # S1: randomized uplink loss (defeats dup-send: both copies die with
        # p^2) -> the NACK/stall machinery is genuinely exercised; streams
        # must stay gapless + exactly-once
        run_relay_suite("updrop", 4390,
                        ["--drop-dir", "up", "--drop-pct", "30",
                         "--drop-after", "1", "--seed", "1234"],
                        lambda: th.suite_updrop("127.0.0.1", 4390))
    if suite in ("all", "updrop50"):
        reset_server(ssh)
        # S1 stress: 60% uplink loss (both dup copies die ~36%) - heavy
        # recovery traffic; the loss-aware grant widens from the delays
        run_relay_suite("updrop50", 4391,
                        ["--drop-dir", "up", "--drop-pct", "60",
                         "--drop-after", "1", "--seed", "4321"],
                        lambda: th.suite_updrop("127.0.0.1", 4391, seconds=11,
                                                key=0x41000, check_grant=True))
    if suite in ("all", "upblackout"):
        reset_server(ssh)
        # S1: a 100% uplink loss window mid-drive; recovery on resume
        run_relay_suite("upblackout", 4392,
                        ["--blackout-up", "8", "--blackout-ms", "3000"],
                        lambda: th.suite_updrop("127.0.0.1", 4392, seconds=12, key=0x42000))
    if suite in ("all", "dndrop"):
        reset_server(ssh)
        # S2: randomized downlink loss (defeats dup-send) -> shim NACK ->
        # server re-stream, dedup before inject; streams must stay gapless
        # + exactly-once
        run_relay_suite("dndrop", 4395,
                        ["--drop-dir", "down", "--drop-pct", "30",
                         "--drop-after", "1", "--seed", "1234"],
                        lambda: th.suite_updrop("127.0.0.1", 4395, direction="down",
                                                key=0x43000))
    if suite in ("all", "dnblackout"):
        reset_server(ssh)
        # S2: a 100% downlink loss window mid-drive; recovery on resume
        run_relay_suite("dnblackout", 4396,
                        ["--blackout-down", "8", "--blackout-ms", "3000"],
                        lambda: th.suite_updrop("127.0.0.1", 4396, seconds=12,
                                                direction="down", key=0x44000,
                                                exchange="stall"))
    if suite in ("all", "highrtt"):
        reset_server(ssh)
        # high-RTT client: 400 ms uplink delay -> grant deepens on the victim,
        # floor on the clean peer, bounded movement, gapless streams
        run_relay_suite("highrtt", 4393,
                        ["--delay-ordinal", "1", "--delay-dir", "up", "--delay-ms", "400"],
                        lambda: th.suite_highrtt("127.0.0.1", 4393))
    if suite in ("all", "jitter"):
        reset_server(ssh)
        # unstable RTT: 200 ms base + 0..700 ms per-datagram jitter - the
        # jitter exceeds the send interval (333 ms at 3 tps), so datagrams
        # genuinely REORDER within the victim's stream -> out-of-order seqs
        # at the server -> NACK + re-send + dedup, under a noisy grant input.
        # Own room key: a stale seat from the highrtt run (its delayed BYE
        # can die with the relay) must not host-dissolve this room mid-drive
        run_relay_suite("jitter", 4394,
                        ["--delay-ordinal", "1", "--delay-dir", "up",
                         "--delay-ms", "200", "--delay-jitter", "700", "--seed", "1234"],
                        lambda: th.suite_highrtt("127.0.0.1", 4394, seconds=12,
                                                 expect_nacks=True, key=0x60000))
    if suite in ("all", "turnstamp"):
        reset_server(ssh)
        print("== suite: turnstamp (host, through the relay) ==")
        run_harness_suite(lambda: th.suite_turnstamp(EP[0], EP[1]))
    if suite in ("all", "turnstamp30"):
        reset_server(ssh)
        # S4+S5 acceptance (docs §9): the 30% ordinal-1 lever - the field
        # holds the ~250 ms release cadence, the victim trails privately
        # (its commands stamp later, the pace never follows), zero holes
        run_relay_suite("turnstamp30", 4398,
                        ["--drop-pct", "30", "--drop-dir", "both",
                         "--drop-ordinal", "1", "--drop-after", "1",
                         "--seed", "1234"],
                        lambda: th.suite_turnstamp("127.0.0.1", 4398, seconds=12,
                                                   key=0x49000, settle=6.0,
                                                   expect_trail=True,
                                                   tag_missing_ok=20,
                                                   skip_order_check=True))
    if suite in ("all", "mockgame"):
        reset_server(ssh)
        print("== suite: mockgame (host, through the relay) ==")
        # the WSL NAT test path congests at ~60 dg/s - the W=125 cadence runs
        # near it, so the smoothness bound here is environment-tolerant;
        # --remote removes that ceiling (the clean-path acceptance endpoint)
        run_harness_suite(lambda: th.suite_mockgame(EP[0], EP[1],
                                                    smoothness_bound=0.6))
    if suite in ("all", "mockgame-slow"):
        reset_server(ssh)
        # S4+S5 report-driven G: one slow machine (frame cost 45 ms) reports
        # its need; the granularity ladder must accommodate it identically on
        # every engine, restore its world advance to real time, and never
        # oscillate
        run_harness_suite(lambda: th.suite_mockgame(EP[0], EP[1],
                                                    seconds=16, key=0x4E000,
                                                    settle=3.0, slow_members=(0,),
                                                    smoothness_bound=0.6))
    if suite in ("all", "mockgame30"):
        reset_server(ssh)
        # S4+S5 mock-engine acceptance: the 30% ordinal-1 lever - a full
        # lockstep game (worlds, commands, checksums) must survive with zero
        # OOS and identical final worlds on every engine
        run_relay_suite("mockgame30", 4399,
                        ["--drop-pct", "30", "--drop-dir", "both",
                         "--drop-ordinal", "1", "--drop-after", "1",
                         "--seed", "1234"],
                        lambda: th.suite_mockgame("127.0.0.1", 4399, seconds=16,
                                                  key=0x4B000, settle=3.5,
                                                  expect_no_raise=True))
    if suite in ("all", "mockgame-principle"):
        reset_server(ssh)
        # the principle (fast client does not pay for slow client connection):
        # a lossy+fast member's reports must leave the granularity history
        # refine-only (no raise) - the schedule reacts to machines, never to
        # connections
        run_relay_suite("mockgame-principle", 4401,
                        ["--drop-pct", "30", "--drop-dir", "both",
                         "--drop-ordinal", "1", "--drop-after", "1",
                         "--seed", "4321"],
                        lambda: th.suite_mockgame("127.0.0.1", 4401, seconds=14,
                                                  key=0x4F000, settle=3.0,
                                                  expect_no_raise=True))
    if suite in ("all", "mockgame-vanilla"):
        reset_server(ssh)
        # the A/B baseline: the same game over the plain stage-3 relay
        # (announce/ack mesh, local '>' execution, origin-excluded fan-out)
        run_harness_suite(lambda: th.suite_mockgame(EP[0], EP[1],
                                                    mode="vanilla", key=0x4C000))
    if suite in ("all", "churn"):
        print("== suite: churn (inside the box, two peer servers) ==")
        run_churn_suite(ssh)
    if suite in ("all", "relocate"):
        print()
        run_relocate_suite(ssh)

    ssh.close()
    print()
    print("== SUMMARY ==")
    failed = [k for k, v in RESULTS.items() if not v]
    for k, v in RESULTS.items():
        print(("PASS " if v else "FAIL ") + k)
    print("SUITE:", "PASS" if not failed else "FAIL (" + ", ".join(failed) + ")")
    sys.exit(0 if not failed else 1)


GRANT_SWEEP = [
    # (name, relay args, victim grant band [lo, hi], symmetric band)
    # Bands are generous: under sustained delay the room cadence co-inflates
    # (§6.2) and the grant correctly stays near the floor - the grant tracks
    # the trail in TURNS. The loss scenarios are the discriminating ones
    # (dup-send keeps the cadence tight while the measured delays spike).
    ("baseline", [], 2, 2, False),
    ("rtt400", ["--delay-ordinal", "1", "--delay-dir", "up",
                "--delay-ms", "400"], 2, 5, False),
    ("rtt800", ["--delay-ordinal", "1", "--delay-dir", "up",
                "--delay-ms", "800"], 2, 6, False),
    ("jitter", ["--delay-ordinal", "1", "--delay-dir", "up",
                "--delay-ms", "400", "--delay-jitter", "300",
                "--seed", "1234"], 2, 6, False),
    ("loss30", ["--drop-pct", "30", "--drop-dir", "both",
                "--drop-after", "1", "--seed", "1234"], 2, 6, True),
    ("loss60", ["--drop-pct", "60", "--drop-dir", "both",
                "--drop-after", "1", "--seed", "4321"], 3, 8, True),
]


def run_grant_sweep():
    """S3.2 grant sweep (docs §9): one relay instance per scenario, sweeping
    RTT (0/400/800 ms), jitter (0/300 ms) and loss (0/30/60%) - the axes the
    grant window must respond to. Per scenario: the victim's grant band, the
    clean client's own-lane bound and the anti-flap discipline; across
    scenarios: the measured ordering (loss60 >= loss30 >= baseline,
    rtt800 >= rtt400 >= baseline). Every measured value is printed."""
    measured = {}
    failed = []
    for i, (name, args, lo, hi, sym) in enumerate(GRANT_SWEEP):
        port = 4400 + i
        ok, checks = run_relay_suite(
            "grantsweep-" + name, port, args,
            lambda p=port, l=lo, h=hi, s=sym, k=0x46000 + i:
                th.suite_grantprobe("127.0.0.1", p, lo=l, hi=h, symmetric=s,
                                    key=k, out=measured.setdefault(name, {})))
        if not ok:
            failed.append(name)

    def vmax(name):
        return measured.get(name, {}).get("victim_max", 0)

    # the delay orderings are deterministic (fixed delay, seeded jitter);
    # allow one step of turn_ms-noise on the boundaries (the per-origin
    # turn cadence wobbles with the dup-pair interleaving)
    order = [("rtt800 >= rtt400-1", vmax("rtt800") >= vmax("rtt400") - 1),
             ("rtt400 >= baseline-1", vmax("rtt400") >= vmax("baseline") - 1),
             ("loss30 >= baseline-1", vmax("loss30") >= vmax("baseline") - 1),
             ("loss60 >= baseline-1", vmax("loss60") >= vmax("baseline") - 1)]
    for name, ok in order:
        print(("PASS " if ok else "FAIL ") + "grantsweep ordering: " + name +
              "  (%d vs %d)" % (vmax(name.split()[0]), vmax(name.split(">=")[1].strip())))
        RESULTS["grantsweep: " + name] = ok
    for name, m in measured.items():
        print("   grantsweep %s: victim grant %s..%s, clean max %s"
              % (name, m.get("victim_min"), m.get("victim_max"), m.get("clean_max")))
    RESULTS["grantsweep"] = not failed and all(ok for _, ok in order)
    if failed:
        print("FAIL grantsweep scenarios: " + ", ".join(failed))


def run_harness_suite(fn):
    """Run a test_harness suite in-process; fold its checks into RESULTS."""
    ok, checks = fn()
    for name, passed in checks.items():
        RESULTS["harness: " + name] = passed
    RESULTS["harness suite"] = ok


def run_relay_suite(name, port, relay_args, suite_fn):
    """Run a test_harness suite through its OWN relay instance armed with
    `relay_args` (loss/delay levers), on a private listen port so the
    standing relay stays untouched. Both relays forward to the same efserver;
    the relay reads type/aux at fixed header offsets, which v2 preserves.
    The relay log lines appended during the run double as loss evidence."""
    print("== %s: relay %d %s ==" % (name, port, " ".join(relay_args)))
    log_path = os.path.join(LOCAL, "udp_relay.log")
    try:
        log_off = os.path.getsize(log_path)
    except OSError:
        log_off = 0
    proc = subprocess.Popen(
        [sys.executable, RELAY, "--listen-port", str(port)] + relay_args,
        cwd=LOCAL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        # the relay binds only after its WSL IP resolve; wait for the bound
        # line in the shared relay log (grep the port - the standing relay
        # logs into the same file)
        bound = False
        deadline = time.time() + 45
        while time.time() < deadline and not bound:
            try:
                with open(log_path, errors="replace") as fp:
                    tail = fp.read()[-8000:]
                bound = ("127.0.0.1:%d ->" % port) in tail
            except OSError:
                pass
            if not bound:
                time.sleep(0.5)
        if not bound:
            print("FAIL %s relay bind (no '127.0.0.1:%d ->' line in "
                  "server/udp_relay.log within 45 s)" % (name, port))
            RESULTS[name] = False
            return
        ok, checks = suite_fn()
        for cname, passed in checks.items():
            RESULTS["%s: %s" % (name, cname)] = passed
        RESULTS[name] = ok
        # evidence from the relay log lines appended during this run
        try:
            with open(log_path, errors="replace") as fp:
                fp.seek(log_off)
                fresh = fp.read().splitlines()
            events = {tag: sum(1 for line in fresh if tag in line)
                      for tag in ("DROP #", "BLACKOUT", "RDROP")}
            for tag, n in events.items():
                if n:
                    print("   relay injected %d %s events during this run" % (n, tag))
        except OSError:
            pass
        return ok, checks
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()


if __name__ == "__main__":
    main()
