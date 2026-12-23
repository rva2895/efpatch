#!/usr/bin/env python3
"""Remote efserver diagnostics: the RTT chain (PONGs, heartbeats with rtt>0)."""
import sys
import paramiko

from local_secrets import REMOTE_HOST, REMOTE_PW

HOST = sys.argv[1] if len(sys.argv) > 1 else REMOTE_HOST
USER = sys.argv[2] if len(sys.argv) > 2 else "root"
PW = sys.argv[3] if len(sys.argv) > 3 else REMOTE_PW

ssh = paramiko.SSHClient()
ssh.set_missing_host_key_policy(paramiko.AutoAddPolicy())
ssh.connect(HOST, 22, USER, PW, timeout=20)
cmds = [
    "grep -c 'PONG slot' /var/log/efserver.log",
    "grep -c 'PROBE slot' /var/log/efserver.log",
    "grep 'HEARTBEAT slot 1' /var/log/efserver.log | grep -v 'rtt 0' | tail -4",
    "grep 'HEARTBEAT slot 1' /var/log/efserver.log | tail -2",
    "grep 'PONG slot' /var/log/efserver.log | tail -4",
    "grep 'PROBE slot' /var/log/efserver.log | tail -4",
    "grep 'KEEPALIVE slot' /var/log/efserver.log | tail -6",
]
for c in cmds:
    _, o, e = ssh.exec_command(c, timeout=30)
    print("$ " + c)
    print(o.read().decode(errors="replace").strip())
ssh.close()
