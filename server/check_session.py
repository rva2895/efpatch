#!/usr/bin/env python3
"""Pull the three logs + liveness for the repro analysis."""
import paramiko
import sys

from local_secrets import ROOT_PW

sys.stdout.reconfigure(errors="replace")
ssh = paramiko.SSHClient()
ssh.set_missing_host_key_policy(paramiko.AutoAddPolicy())
ssh.connect("localhost", 22, "root", ROOT_PW, timeout=10)
for cmd in [
    "pgrep -af efserver | grep -v grep | head -1 || echo EFSERVER-DEAD",
    "systemctl is-active efserver",
    "awk '/02:3[0-9]:|02:4[0-9]:|02:5[0-9]:/' /tmp/efserver.log | tail -60",
    "grep -c 'DATA slot' /tmp/efserver.log",
]:
    _, out, err = ssh.exec_command(cmd, timeout=15)
    print(">> " + cmd[:60])
    print(out.read().decode(errors="replace"))
    e = err.read().decode(errors="replace").strip()
    if e:
        print("[err]", e[-200:])
ssh.close()
