#!/usr/bin/env python3
"""Pull the recent join/drop/DATA lines from efserver's log."""
import paramiko
import sys

from local_secrets import ROOT_PW

sys.stdout.reconfigure(errors="replace")
ssh = paramiko.SSHClient()
ssh.set_missing_host_key_policy(paramiko.AutoAddPolicy())
ssh.connect("localhost", 22, "root", ROOT_PW, timeout=10)
cmd = "grep -E 'joined|dropped|DATA slot' /tmp/efserver.log | tail -30"
_, out, err = ssh.exec_command(cmd, timeout=10)
print(out.read().decode(errors="replace"))
e = err.read().decode(errors="replace").strip()
if e:
    print("[err]", e[-300:])
ssh.close()
