#!/usr/bin/env python3
"""Relocation end-to-end test: two peer-configured efservers inside WSL,
clients (test_client.py relocate) run inside the box on 127.0.0.1.

Restores the systemd efserver service afterwards."""
import sys
import time
import paramiko

sys.stdout.reconfigure(errors="replace")
HOST, USER, PW = "localhost", "root", "***REDACTED***"
DIR = "/root/efserver-src/server"


def run(ssh, cmd, timeout=60):
    _, out, err = ssh.exec_command(cmd, timeout=timeout)
    return out.read().decode(errors="replace"), err.read().decode(errors="replace")


def main():
    ssh = paramiko.SSHClient()
    ssh.set_missing_host_key_policy(paramiko.AutoAddPolicy())
    ssh.connect(HOST, username=USER, password=PW, timeout=15)
    sftp = ssh.open_sftp()
    for f in ("efserver.c", "protocol.h", "test_client.py"):
        sftp.put(r"C:\Users\Vasya\source\repos\efpatch\server" + "\\" + f,
                 DIR + "/" + f)
    sftp.close()

    run(ssh, "systemctl stop efserver; pkill -x efserver; sleep 0.3; true")
    # fire-and-forget: backgrounded servers hold the channel open - do not read
    ssh.exec_command(
        "cd %s && nohup ./efserver 4380 2 '127.0.0.1:4381' > /tmp/efA.log 2>&1 < /dev/null & "
        "cd %s && nohup ./efserver 4381 2 '127.0.0.1:4380' > /tmp/efB.log 2>&1 < /dev/null &"
        % (DIR, DIR), timeout=5)
    time.sleep(1)
    out, _ = run(ssh, "pgrep -ax efserver")
    print("servers:", out.strip().replace("\n", " | "))

    out, _ = run(ssh, "cd %s && timeout 60 python3 test_client.py 127.0.0.1 4380 relocate 2>&1" % DIR,
                 timeout=90)
    print("--- relocate test (inside box) ---")
    print(out)

    out, _ = run(ssh, "tail -25 /tmp/efA.log; echo ===; tail -12 /tmp/efB.log")
    print("--- server logs ---")
    print(out)

    run(ssh, "pkill -x efserver; sleep 0.3; systemctl reset-failed efserver 2>/dev/null; "
             "systemctl start efserver; sleep 1; systemctl is-active efserver")
    out, _ = run(ssh, "pgrep -ax efserver")
    print("restored:", out.strip())

    out, _ = run(ssh, "grep -E 'relocating|REDIRECT|created|joined|dropped' /tmp/efA.log | tail -12")
    print("--- A lifecycle ---")
    print(out)
    ssh.close()


if __name__ == "__main__":
    main()
