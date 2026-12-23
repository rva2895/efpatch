#!/usr/bin/env python3
"""Dump the efserver log from the drop window onward."""
import paramiko
import sys

from local_secrets import ROOT_PW

sys.stdout.reconfigure(errors="replace")
ssh = paramiko.SSHClient()
ssh.set_missing_host_key_policy(paramiko.AutoAddPolicy())
ssh.connect("localhost", 22, "root", ROOT_PW, timeout=10)
cmd = "awk '/02:24:2[0-9]/,0' /tmp/efserver.log"
_, out, err = ssh.exec_command(cmd, timeout=15)
print(out.read().decode(errors="replace"))
ssh.close()
