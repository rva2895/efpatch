#!/usr/bin/env python3
"""Install + enable an efserver systemd unit inside the WSL test box so the
server survives distro/VM restarts, then (re)start it."""
import paramiko
import time
import sys

from local_secrets import ROOT_PW

sys.stdout.reconfigure(errors="replace")

UNIT = """[Unit]
Description=efserver (SW:GB server-relay)
After=network.target

[Service]
Type=simple
WorkingDirectory=/root/efserver-src/server
ExecStart=/root/efserver-src/server/efserver 4380 2
StandardOutput=append:/tmp/efserver.log
StandardError=inherit
Restart=always
RestartSec=2

[Install]
WantedBy=multi-user.target
"""

ssh = paramiko.SSHClient()
ssh.set_missing_host_key_policy(paramiko.AutoAddPolicy())
ssh.connect("localhost", 22, "root", ROOT_PW, timeout=15)

sftp = ssh.open_sftp()
with sftp.open("/etc/systemd/system/efserver.service", "w") as f:
    f.write(UNIT)
sftp.close()

for cmd in [
    "pkill -f 'efserver 4380'; sleep 0.5; true",
    "systemctl daemon-reload",
    "systemctl enable efserver",
    "systemctl restart efserver",
    "systemctl is-active efserver",
    "pgrep -af efserver | grep -v grep | head -2",
    "tail -4 /tmp/efserver.log",
]:
    _, out, err = ssh.exec_command(cmd, timeout=15)
    o = out.read().decode(errors="replace").strip()
    e = err.read().decode(errors="replace").strip()
    print(f"> {cmd}\n{o}" + (f"\n[err] {e}" if e else ""))

ssh.close()
print("done")
