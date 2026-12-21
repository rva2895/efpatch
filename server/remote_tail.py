#!/usr/bin/env python3
"""Pull the efserver log's tail (the current session, minus stats lines)."""
import sys
import paramiko

HOST = sys.argv[1] if len(sys.argv) > 1 else "***REDACTED***"
USER = sys.argv[2] if len(sys.argv) > 2 else "root"
PW = sys.argv[3] if len(sys.argv) > 3 else "***REDACTED***"

ssh = paramiko.SSHClient()
ssh.set_missing_host_key_policy(paramiko.AutoAddPolicy())
ssh.connect(HOST, 22, USER, PW, timeout=20)
_, o, _ = ssh.exec_command("tail -70 /var/log/efserver.log | grep -vE 'stats:' | head -55",
                           timeout=30)
print(o.read().decode(errors="replace"))
ssh.close()
