#!/usr/bin/env python3
"""Deploy efserver to a remote Linux box: upload sources, build, install the
systemd unit, enable + start, verify. Credentials are NOT stored here - pass
them on the command line.

Usage:
  python deploy_remote.py <host> <user> <password> [port] [verbosity]
"""
import sys
import paramiko

sys.stdout.reconfigure(errors="replace")

LOCAL = r"C:\Users\Vasya\source\repos\efpatch\server"
DIR = "/root/efserver-src/server"
UPLOAD = ("efserver.c", "protocol.h", "Makefile")

UNIT = """[Unit]
Description=efserver (SW:GB server-relay)
After=network.target

[Service]
Type=simple
WorkingDirectory={workdir}
ExecStart={workdir}/efserver {port} {verbose}
StandardOutput=append:/var/log/efserver.log
StandardError=inherit
Restart=always
RestartSec=2

[Install]
WantedBy=multi-user.target
"""


def sh(ssh, cmd, timeout=60):
    _, out, err = ssh.exec_command(cmd, timeout=timeout)
    o = out.read().decode(errors="replace").strip()
    e = err.read().decode(errors="replace").strip()
    return o, e


def main():
    host = sys.argv[1] if len(sys.argv) > 1 else "127.0.0.1"
    user = sys.argv[2] if len(sys.argv) > 2 else "root"
    pw = sys.argv[3] if len(sys.argv) > 3 else ""
    port = sys.argv[4] if len(sys.argv) > 4 else "4380"
    verbose = sys.argv[5] if len(sys.argv) > 5 else "1"

    ssh = paramiko.SSHClient()
    ssh.set_missing_host_key_policy(paramiko.AutoAddPolicy())
    ssh.connect(host, 22, user, pw, timeout=20)
    print("connected to %s" % host)

    # environment check
    for cmd in ["uname -a", "gcc --version | head -1 || true",
                "make --version | head -1 || true",
                "systemctl --version | head -1 || true",
                "ss -ulnp | grep %s || true" % port]:
        o, _ = sh(ssh, cmd, timeout=20)
        print("env: " + (o.splitlines()[0] if o else "(empty)"))

    # bootstrap build tools when missing
    o, _ = sh(ssh, "command -v gcc; command -v make")
    if "gcc" not in o or "make" not in o:
        print("installing build tools (dnf/apt)...")
        for cmd in ["dnf install -y gcc make 2>&1 | tail -2 || true",
                    "apt-get update -qq 2>&1 | tail -1; apt-get install -y gcc make 2>&1 | tail -2 || true"]:
            o, _ = sh(ssh, cmd, timeout=600)
            print(o)
        o, _ = sh(ssh, "command -v gcc; command -v make")
        if "gcc" not in o or "make" not in o:
            print("BUILD TOOLS UNAVAILABLE - aborting")
            sys.exit(1)

    # upload sources
    sftp = ssh.open_sftp()
    sh(ssh, "mkdir -p %s" % DIR)
    for f in UPLOAD:
        sftp.put(LOCAL + "\\" + f, DIR + "/" + f)
    print("uploaded: " + ", ".join(UPLOAD))
    sftp.close()

    # build
    out, err = sh(ssh, "cd %s && make clean >/dev/null && make 2>&1" % DIR, timeout=120)
    print("build:\n" + (out or err))
    # "efserver" appears in make's error lines too (*** [Makefile:6: efserver]
    # Error 1) - a success check on the name alone false-positives on a failed
    # build and leaves the unit pointing at a deleted binary (the remote
    # restart-loop incident). Require the build to be clean.
    if "error" in (out + err).lower() or "efserver" not in (out + err):
        print("BUILD FAILED")
        sys.exit(1)

    # systemd unit
    unit = UNIT.format(workdir=DIR, port=port, verbose=verbose)
    sftp = ssh.open_sftp()
    with sftp.open("/etc/systemd/system/efserver.service", "w") as f:
        f.write(unit)
    sftp.close()
    for cmd in ["pkill -x efserver 2>/dev/null; sleep 0.3; true",
                "systemctl daemon-reload",
                "systemctl enable efserver",
                "systemctl restart efserver",
                "sleep 1; systemctl is-active efserver",
                "firewall-cmd --permanent --add-port=%s/udp 2>/dev/null; "
                "firewall-cmd --reload 2>/dev/null; true" % port,
                "firewall-cmd --list-ports 2>/dev/null || true",
                "ss -ulnp | grep %s" % port,
                "tail -2 /var/log/efserver.log"]:
        o, e = sh(ssh, cmd, timeout=30)
        print("> %s\n%s" % (cmd.split(";")[-1].strip(), o or e))

    ssh.close()
    print("deployed: efserver udp/%s on %s" % (port, host))


if __name__ == "__main__":
    main()
