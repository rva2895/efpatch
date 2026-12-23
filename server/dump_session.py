#!/usr/bin/env python3
"""Dump the matched-session window from efserver's verbose log."""
import paramiko
import sys

from local_secrets import ROOT_PW

sys.stdout.reconfigure(errors="replace")
ssh = paramiko.SSHClient()
ssh.set_missing_host_key_policy(paramiko.AutoAddPolicy())
ssh.connect("localhost", 22, "root", ROOT_PW, timeout=10)
cmd = "awk '/02:23:1[0-9]/,0' /tmp/efserver.log | head -80"
_, out, err = ssh.exec_command(cmd, timeout=15)
print(out.read().decode(errors="replace"))
e = err.read().decode(errors="replace").strip()
if e:
    print("[err]", e[-300:])
ssh.close()
