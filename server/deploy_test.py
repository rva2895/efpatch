#!/usr/bin/env python3
"""Deploy + smoke-test efserver on the Linux test box over SSH.

Reads connection details from args. Uploads server/ sources, builds with make,
starts the server, runs test_client.py against it locally on the box, prints
the summary, then leaves the server running (or stops it with --stop).
"""
import sys
import time
import paramiko

from local_secrets import ROOT_PW

HOST = sys.argv[1] if len(sys.argv) > 1 else "localhost"
USER = "root"
PW = sys.argv[2] if len(sys.argv) > 2 else ROOT_PW
PORT = 22
LOCAL = r"C:\Users\Vasya\source\repos\efpatch\server"


def run(ssh, cmd, timeout=120):
    stdin, stdout, stderr = ssh.exec_command(cmd, timeout=timeout)
    out = stdout.read().decode(errors="replace")
    err = stderr.read().decode(errors="replace")
    rc = stdout.channel.recv_exit_status()
    return rc, out, err


def main():
    ssh = paramiko.SSHClient()
    ssh.set_missing_host_key_policy(paramiko.AutoAddPolicy())
    ssh.connect(HOST, PORT, USER, PW, timeout=15)

    run(ssh, "mkdir -p /root/efserver-src/server")
    sftp = ssh.open_sftp()
    for f in ("efserver.c", "protocol.h", "Makefile", "test_client.py"):
        sftp.put(f"{LOCAL}\\{f}", f"/root/efserver-src/server/{f}")
    sftp.close()

    rc, out, err = run(ssh, "cd /root/efserver-src/server && make clean && make 2>&1")
    print("--- build ---")
    print(out or err)
    if rc != 0:
        print("BUILD FAILED"); sys.exit(1)

    run(ssh, "pkill -x efserver; sleep 0.3; true")
    # systemd owns the service when installed (install_service.py); fall back
    # to a fire-and-forget nohup instance only on boxes without the unit.
    rc, out, _ = run(ssh, "systemctl reset-failed efserver 2>/dev/null; systemctl restart efserver 2>/dev/null; systemctl is-active efserver 2>/dev/null")
    if "active" not in out:
        ssh.exec_command(
            "cd /root/efserver-src/server && nohup ./efserver 4380 2 > /tmp/efserver.log 2>&1 < /dev/null &",
            timeout=5)
        time.sleep(1.0)
    rc, out, _ = run(ssh, "pgrep -af efserver | head -2")
    print("--- server ---")
    print(out.strip())

    rc, out, err = run(ssh, "cd /root/efserver-src/server && timeout 20 python3 test_client.py 127.0.0.1 4380 2>&1")
    print("--- smoke test ---")
    print(out)
    if err.strip():
        print("stderr:", err[-500:])

    rc2, log, _ = run(ssh, "tail -20 /tmp/efserver.log")
    print("--- server log ---")
    print(log)

    # leave the server running for the game client to connect to
    ssh.close()


if __name__ == "__main__":
    main()
