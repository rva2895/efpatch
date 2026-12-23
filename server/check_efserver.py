#!/usr/bin/env python3
import paramiko
import sys

from local_secrets import ROOT_PW

sys.stdout.reconfigure(errors="replace")
ssh = paramiko.SSHClient()
ssh.set_missing_host_key_policy(paramiko.AutoAddPolicy())
ssh.connect("localhost", 22, "root", ROOT_PW, timeout=10)

cmds = [
    "pgrep -af efserver | grep -v grep | head -1",
    "grep -c 'DATA slot' /tmp/efserver.log",
    "grep -c 'joined' /tmp/efserver.log",
    "tail -16 /tmp/efserver.log",
]
for cmd in cmds:
    _, out, err = ssh.exec_command(cmd, timeout=10)
    print(">> " + cmd[:50])
    print(out.read().decode(errors="replace"))
    e = err.read().decode(errors="replace").strip()
    if e:
        print("[err]", e[-300:])
ssh.close()
