#!/usr/bin/env python3
"""UDP relay 127.0.0.1:4380 <-> WSL2 efserver.

Windows 10 + WSL2 NAT mode cannot forward loopback UDP into WSL2 (mirrored
networking requires Win11 22H2+), so this relay owns the loopback endpoint:
game clients talk to 127.0.0.1:4380 and every datagram is forwarded to the
efserver inside WSL2 (and replies back), NAT-style, one uplink socket per
game client. The WSL2 IP is re-resolved periodically by a dedicated resolver
thread so the relay survives WSL restarts and IP regeneration.

Threading model (docs/server-relay-design.md §2.4):
  - main loop: select() + per-client forwarding ONLY. It never spawns a
    subprocess; a wsl.exe hang cannot stall forwarding anymore.
  - resolver thread (daemon): calls wsl.exe every RESOLVE_EVERY seconds and
    publishes the current IP. The resolve is hang-proof by construction:
    child stdout/stderr go to a temp FILE, not a pipe, so a WSL-side
    grandchild holding the write end can never wedge us on pipe EOF, and
    Popen.wait(timeout) reliably returns after the kill.
  - failures keep the last-known-good IP; WSL is auto-booted by the periodic
    wsl.exe calls if the VM is stopped.

Designed to never exit: all socket errors are swallowed and logged.
Run at logon (Startup folder entry) via pythonw.
"""
import socket
import select
import subprocess
import tempfile
import threading
import time
import sys
import os
import errno

CREATE_NO_WINDOW = 0x08000000      # keep wsl.exe console flashes invisible

LISTEN_ADDR = ("127.0.0.1", 4380)
WSL_PORT = 4380
RESOLVE_EVERY = 30.0     # seconds between WSL IP re-resolutions (resolver thread)
RESOLVE_TIMEOUT = 5.0    # per-command subprocess timeout
IDLE_TIMEOUT = 120.0     # drop per-client uplinks idle longer than this
LOG_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "udp_relay.log")

_resolve_lock = threading.Lock()          # guards _wsl_ip
_wsl_ip = None                            # last-known-good WSL eth0 IP
_first_ip = threading.Event()             # set on the first successful resolve

WSL_CMDS = [
    ["wsl.exe", "-e", "/usr/sbin/ip", "-4", "addr", "show", "dev", "eth0"],
    ["wsl.exe", "sh", "-lc", "hostname -I"],
]


def log(msg):
    stamp = time.strftime("%H:%M:%S")
    try:
        with open(LOG_PATH, "a", encoding="utf-8") as fp:
            fp.write(f"[{stamp}] {msg}\n")
    except OSError:
        pass
    print(msg, flush=True)


def _run_capture(cmd):
    """Run cmd with stdout captured to a FILE (never a pipe).

    check_output(timeout=...) must kill the child and then read the pipe to
    EOF; if a WSL-side grandchild inherited the write end, EOF never comes
    and the call blocks indefinitely (the old freeze). With a temp file the
    wait is on the process handle only, so the timeout always holds.
    """
    with tempfile.TemporaryFile() as out, tempfile.TemporaryFile() as err:
        p = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=out,
                             stderr=err, creationflags=CREATE_NO_WINDOW)
        try:
            p.wait(timeout=RESOLVE_TIMEOUT)
        except subprocess.TimeoutExpired:
            p.kill()
            try:
                p.wait(timeout=2.0)      # file-backed: no pipe EOF to wait for
            except subprocess.TimeoutExpired:
                pass
            raise TimeoutError(f"{' '.join(cmd[:2])} timed out")
        out.seek(0)
        return out.read()


def resolve_wsl_ip():
    """Current eth0 address of the WSL2 box (None if unavailable)."""
    for cmd in WSL_CMDS:
        try:
            raw = _run_capture(cmd)
        except Exception as exc:
            log(f"wsl resolve failed ({cmd[1:3]}): {exc}")
            continue
        try:
            text = raw.decode("utf-16-le", errors="ignore") if raw.startswith(b"\xff\xfe") \
                else raw.decode(errors="ignore")
        except Exception:
            continue
        for tok in text.replace("\x00", " ").split():
            if "." in tok and tok[0].isdigit():
                return tok.split("/")[0]
    log("wsl ip resolve failed")
    return None


def resolver_thread():
    """Publishes the current WSL IP every RESOLVE_EVERY seconds. Never exits."""
    while True:
        ip = None
        try:
            ip = resolve_wsl_ip()
        except Exception as exc:            # belt and braces: the thread must not die
            log(f"resolver thread exception (ignored): {exc!r}")
        if ip:
            global _wsl_ip
            with _resolve_lock:
                changed = (_wsl_ip != ip)
                _wsl_ip = ip
            _first_ip.set()
            if changed:
                log(f"resolver: WSL IP -> {ip}")
        else:
            _first_ip.clear()               # last-known-good stays published
        time.sleep(RESOLVE_EVERY)


def current_wsl_ip():
    with _resolve_lock:
        return _wsl_ip


def no_reset(s):
    """Stop Windows reporting stale ICMP port-unreachable as WSAECONNRESET
    on recvfrom (the classic Windows UDP reset wedge)."""
    try:
        s.ioctl(socket.SIO_UDP_CONNRESET, False)
    except (AttributeError, OSError):
        pass


def main():
    t = threading.Thread(target=resolver_thread, name="wsl-resolver", daemon=True)
    t.start()

    waited = 0
    while not _first_ip.wait(5.0):
        waited += 5
        log(f"wsl ip not found yet - retrying (wsl.exe call also boots the VM; waited {waited} s)")

    wsl_ip = current_wsl_ip()

    listen = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    listen.bind(LISTEN_ADDR)
    listen.setblocking(False)
    no_reset(listen)

    mappings = {}          # client_ep -> uplink socket (connected to WSL:4380)
    uplink_by_fd = {}      # uplink fileno -> client_ep
    last_seen = {}         # client_ep -> monotonic time
    log(f"efserver relay: 127.0.0.1:4380 -> {wsl_ip}:4380")

    while True:
        now = time.time()

        # the resolver thread owns WSL IP discovery; we only pick up changes
        new_ip = current_wsl_ip()
        if new_ip and new_ip != wsl_ip:
            log(f"efserver relay: WSL IP changed {wsl_ip} -> {new_ip}")
            wsl_ip = new_ip
            for s in mappings.values():
                s.connect((wsl_ip, WSL_PORT))     # re-point existing uplinks

        # idle uplink garbage collection
        for ep in [ep for ep, t2 in last_seen.items() if now - t2 > IDLE_TIMEOUT]:
            s = mappings.pop(ep, None)
            if s:
                uplink_by_fd.pop(s.fileno(), None)
                s.close()
            last_seen.pop(ep, None)

        try:
            rl, _, _ = select.select(
                [listen] + list(mappings.values()), [], [], 1.0)

            for sock in rl:
                if sock is listen:
                    try:
                        data, ep = sock.recvfrom(2048)
                    except (ConnectionResetError, ConnectionAbortedError):
                        continue                        # stale ICMP error; nothing to read
                    if not data:
                        continue
                    up = mappings.get(ep)
                    if up is None:
                        up = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
                        up.setblocking(False)
                        no_reset(up)
                        up.connect((wsl_ip, WSL_PORT))
                        mappings[ep] = up
                        uplink_by_fd[up.fileno()] = ep
                        log(f"efserver relay: new client {ep}")
                    last_seen[ep] = now
                    try:
                        up.send(data)
                    except OSError:
                        pass                            # efserver hiccup; GTD/relay retry logic handles it
                else:
                    ep = uplink_by_fd.get(sock.fileno())
                    if ep is None:
                        continue
                    last_seen[ep] = now
                    try:
                        data = sock.recv(2048)
                    except (ConnectionResetError, ConnectionAbortedError):
                        continue
                    if data:
                        try:
                            listen.sendto(data, ep)
                        except OSError:
                            pass
        except Exception as exc:                        # never exit on a transient socket error
            try:
                log(f"relay loop exception (ignored): {exc!r}")
            except Exception:
                pass

        time.sleep(0.02)


if __name__ == "__main__":
    main()
