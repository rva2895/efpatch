#!/usr/bin/env python3
"""Server-relay test suite runner.

Suites (each is a test_client.py mode):
  basic     2 clients, one server: WELCOME/slots/DATA fan-out/PROBE/HEARTBEAT
            + SLOTTABLE broadcast. Runs from the host THROUGH the relay.
  rooms     two concurrent lobbies: slot isolation, no cross-room leak,
            BYE seat reuse. Runs from the host THROUGH the relay.
  relocate  two peer-configured efservers: REPORT -> RELOCATE -> room
            re-formed on the peer -> straggler REDIRECT. Runs INSIDE the WSL
            box (the clients reach both instances directly); the systemd
            service is stopped for the duration and restored after.

Usage:
  python run_tests.py                     # deploy + all suites
  python run_tests.py --suite relocate    # one suite
  python run_tests.py --no-deploy         # skip upload/make (binaries current)

The in-engine (shim) behaviour is verified manually: launch two game
instances and check the client logs for the world/turn trace, the countdown
lock lines, and the absence of inject drops.
"""
import io
import sys
import time
import subprocess
import paramiko

sys.stdout.reconfigure(errors="replace")
sys.path.insert(0, r"C:\Users\Vasya\source\repos\efpatch\server")
import test_harness as th

HOST, USER, PW = "localhost", "root", "***REDACTED***"
LOCAL = r"C:\Users\Vasya\source\repos\efpatch\server"
DIR = "/root/efserver-src/server"
UPLOAD = ("efserver.c", "protocol.h", "test_client.py")
TEST = LOCAL + r"\test_client.py"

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
    args = sys.argv[1:]
    while args:
        a = args.pop(0)
        if a == "--suite":
            suite = args.pop(0)
        elif a == "--no-deploy":
            deploy_on = False

    ssh = paramiko.SSHClient()
    ssh.set_missing_host_key_policy(paramiko.AutoAddPolicy())
    ssh.connect(HOST, username=USER, password=PW, timeout=15)

    if deploy_on:
        if not deploy(ssh):
            print("DEPLOY FAILED - aborting")
            sys.exit(1)
    if not ensure_systemd_server(ssh):
        print("SYSTEMD SERVER NOT ACTIVE - aborting")
        sys.exit(1)

    print()
    if suite in ("all", "basic"):
        print("== suite: basic (host, through the relay) ==")
        run_host_suite("basic")
    if suite in ("all", "rooms"):
        print("== suite: rooms (host, through the relay) ==")
        run_host_suite("rooms")
    if suite in ("all", "full8"):
        print("== suite: full8 (host, through the relay) ==")
        run_harness_suite(lambda: th.suite_full8("127.0.0.1", 4380))
    if suite in ("all", "ingame"):
        print("== suite: ingame (host, through the relay) ==")
        run_harness_suite(lambda: th.suite_ingame("127.0.0.1", 4380))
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


def run_harness_suite(fn):
    """Run a test_harness suite in-process; fold its checks into RESULTS."""
    ok, checks = fn()
    for name, passed in checks.items():
        RESULTS["harness: " + name] = passed
    RESULTS["harness suite"] = ok


if __name__ == "__main__":
    main()
