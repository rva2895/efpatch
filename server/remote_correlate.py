#!/usr/bin/env python3
"""Pull the efserver log's KEEPALIVE/PONG statistics and tail."""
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
    "grep -c 'KEEPALIVE slot' /var/log/efserver.log",
    "grep -c 'PONG slot' /var/log/efserver.log",
    "grep -E 'KEEPALIVE slot' /var/log/efserver.log | tail -6",
    "grep -E 'PONG slot' /var/log/efserver.log | tail -6",
    "tail -12 /var/log/efserver.log",
]
for c in cmds:
    _, o, e = ssh.exec_command(c, timeout=30)
    print("$ " + c)
    print(o.read().decode(errors="replace").strip())
ssh.close()
