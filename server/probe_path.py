#!/usr/bin/env python3
"""Query the test box's IP, then probe UDP 4380 to it from this machine."""
import sys
import time
import paramiko
import socket
import struct

from local_secrets import ROOT_PW

ssh = paramiko.SSHClient()
ssh.set_missing_host_key_policy(paramiko.AutoAddPolicy())
ssh.connect("localhost", 22, "root", ROOT_PW, timeout=10)
_, out, _ = ssh.exec_command("ip -4 addr show dev eth0 | awk '/inet /{print $2}'", timeout=10)
out = out.read().decode()
print("addrs:", out.strip())

ips = [a.split("/")[0] for a in out.split() if a]
ip = ips[0].strip() if ips else None
print("chosen IP:", ip)

if ip:
    MAGIC = 0x53524742
    d = struct.pack("<IIBBH", MAGIC, 0, 1, 0, 0)   # HELLO
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.settimeout(2)
    s.sendto(d, (ip, 4380))
    try:
        r, _ = s.recvfrom(2048)
        _, token, t, aux, _ = struct.unpack("<IIBBH", r[:12])
        print(f"UDP REACHABLE: type={t} slot={aux} token={token:08X}")
    except socket.timeout:
        print("UDP no reply to", ip)
    except ConnectionResetError as e:
        print("UDP refused to", ip, e)
ssh.close()
