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
import ctypes
import random
import subprocess
import tempfile
import threading
import time
import sys
import os
import errno
import argparse

CREATE_NO_WINDOW = 0x08000000      # keep wsl.exe console flashes invisible

LISTEN_ADDR = ("127.0.0.1", 4380)
WSL_PORT = 4380
RESOLVE_EVERY = 10.0     # seconds between WSL IP re-resolutions (resolver thread).
                         # 30 s made every WSL re-IP a ~30 s uplink blackout: the
                         # uplink sockets send into the stale IP until re-pointed
                         # (the sends die silently, swallowed) - HELLOs, keepalives
                         # and everything else vanish; the efserver then times its
                         # members out at +10 s. 10 s bounds the blackout to the
                         # suite join windows.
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


SIO_UDP_CONNRESET = 0x9800000F   # _WSAIOW(IOC_VENDOR,12): IOC_IN|0x18000000|12.
                                 # (0x1800000F - the value some references and
                                 # our shim define carried - is wrong; only
                                 # 0x9800000F is accepted by WSAIoctl.)


def no_reset(s):
    """Ask Windows not to report stale ICMP port-unreachable as WSAECONNRESET
    on recvfrom (the classic Windows UDP reset wedge). NOTE: on Windows 10/11
    the error still surfaces even with the ioctl accepted - the load-bearing
    defense is the ConnectionResetError catch-and-continue in both forward
    loops below; this call only reduces the noise. socket.ioctl cannot be
    used (Python 3.13 dropped the SIO_UDP_CONNRESET constant and rejects
    non-whitelisted ioctl values), so WSAIoctl goes through ctypes."""
    if os.name != "nt":
        return
    try:
        ws2_32 = ctypes.WinDLL("ws2_32", use_last_error=True)
        ws2_32.WSAIoctl.argtypes = [ctypes.c_void_p, ctypes.c_ulong,
                                    ctypes.c_void_p, ctypes.c_ulong,
                                    ctypes.c_void_p, ctypes.c_ulong,
                                    ctypes.POINTER(ctypes.c_ulong),
                                    ctypes.c_void_p, ctypes.c_void_p]
        ws2_32.WSAIoctl.restype = ctypes.c_int
        zero = ctypes.c_ulong(0)
        ret = ctypes.c_ulong(0)
        ws2_32.WSAIoctl(ctypes.c_void_p(s.fileno()), SIO_UDP_CONNRESET,
                        ctypes.byref(zero), ctypes.sizeof(zero),
                        None, 0, ctypes.byref(ret), None, None)
    except (AttributeError, OSError):
        pass


# ---------------------------------------------------------------------------
# Forced-loss injection (experiment lever, docs/server-relay-design.md §11):
# deterministically drop SR_T_DATA datagrams so the engine's RESEND recovery
# engages while the shim and efserver stay healthy. Dropping DATA only (never
# control frames) keeps the session alive: the shim sees a clean relay stream
# with holes, and the receiving engine's serial-gap logic (TXResendRequest ->
# TXResendReply / SendStoredMessages, all DP-direct) fills them. The client
# shim logs then show, per frame serial, which path delivered: inject origin=N
# (relay) vs RESEND txrpl/txstore on the sender with no inject on the receiver
# (DP RESEND recovery). Wire header: [u32 magic][u32 token][u8 type]...
# ('SRGB' little-endian at 0, SR_T_DATA = 3 at byte 8, origin member id at 9).
# ---------------------------------------------------------------------------
SR_MAGIC = 0x53524742      # 'SRGB'
SR_T_DATA = 3
SR_T_RELEASE = 22         # S4+S5 stream-mode turn release (loss-eligible stream traffic)

_drop_cfg = None           # argparse namespace, None = disabled
_pct_cfg = None            # argparse namespace, None = disabled
_pct_state = {"n": 0, "last": 0.0}
_delay_cfg = None          # argparse namespace, None = disabled
_blackout_cfg = None       # argparse namespace, None = disabled
_blackout_state = {"n": 0, "last": 0.0}
_delay_q = []              # (due_monotonic, direction, ep, data) - FIFO per key
_client_ord = {}           # client_ep -> connection ordinal (1st, 2nd, ... seen)
_rng = random.Random()     # seeded in main() (for --delay-jitter)


def is_sr_data(data):
    """True if this datagram is loss-lever-eligible stream traffic: SR_T_DATA
    and (S4+S5) SR_T_RELEASE - both are sequenced per-destination DATA-stream
    datagrams whose loss the recovery lanes own. Control frames always pass
    so the seat, the heartbeat and the S1 ACK/NACK exchange all stay alive."""
    return len(data) >= 12 \
        and int.from_bytes(data[0:4], "little") == SR_MAGIC \
        and data[8] in (SR_T_DATA, SR_T_RELEASE)


def drop_should_drop(data, client_ep, direction, now):
    """True if this datagram is a configured loss. Deterministic every-Kth
    per (client, direction) counter; control frames always pass."""
    if not _drop_cfg or not _drop_cfg.drop_every:
        return False
    if now - _drop_cfg.t0 < _drop_cfg.drop_after:
        return False
    if _drop_cfg.drop_dir not in ("both", direction):
        return False
    if _drop_cfg.drop_peer and client_ep[1] != _drop_cfg.drop_peer:
        # --drop-peer N selects the local UDP port the game shim took (stable
        # across relay restarts of a given game instance); 0 = all clients.
        return False
    if _drop_cfg.drop_ordinal and _client_ord.get(client_ep) != _drop_cfg.drop_ordinal:
        # --drop-ordinal N selects the Nth client to CONNECT through this
        # relay (1-based; 0 = all) - arms the lever before the games launch.
        return False
    if len(data) >= 12:
        magic = int.from_bytes(data[0:4], "little")
        dtype = data[8]
        if magic == SR_MAGIC and dtype != SR_T_DATA and dtype != SR_T_RELEASE:
            return False                    # control frames always pass (RELEASE
                                            # is a data-stream datagram - S4+S5:
                                            # the turn clock must be loss-exercised)
        if magic != SR_MAGIC:
            return False                    # never touch foreign datagrams
    key = (client_ep, direction)
    n = _drop_cfg.counts.get(key, 0) + 1
    _drop_cfg.counts[key] = n
    if n <= _drop_cfg.drop_skip:
        return False
    hit = (n % _drop_cfg.drop_every) == 0
    if hit:
        origin = data[9] if len(data) >= 12 else "?"
        log(f"DROP #{n} dir={direction} client={client_ep[1]} origin={origin} "
            f"(every {_drop_cfg.drop_every})")
    return hit


def pct_should_drop(data, client_ep, direction, now):
    """True with --drop-pct probability per DATA datagram (independent,
    seeded). Unlike the deterministic every-Kth lever - whose adjacent
    counter slots can never both be drop-slots, so it cannot defeat
    proactive duplicate transmission - this kills both copies of a pair
    with p^2 probability, which is what genuinely exercises the NACK/stall
    recovery machinery once dup-send exists."""
    if not _pct_cfg or not _pct_cfg.drop_pct:
        return False
    if _pct_cfg.drop_dir not in ("both", direction):
        return False
    if _pct_cfg.drop_peer and client_ep[1] != _pct_cfg.drop_peer:
        return False
    if _pct_cfg.drop_ordinal and _client_ord.get(client_ep) != _pct_cfg.drop_ordinal:
        return False
    if now - _pct_cfg.t0 < _pct_cfg.drop_after:
        return False
    if not is_sr_data(data):
        return False
    if _rng.random() * 100.0 >= _pct_cfg.drop_pct:
        return False
    _pct_state["n"] += 1
    if now - _pct_state["last"] >= 1.0:
        _pct_state["last"] = now
        log(f"RDROP dir={direction} count={_pct_state['n']} (pct={_pct_cfg.drop_pct}%)")
    return True


def delay_hold(data, client_ep, direction, now):
    """True if this datagram is held for --delay-ms before forwarding (the
    stage-2 experiment lever: deterministic asymmetric latency). With
    --delay-jitter, uniform random 0..MS is added PER DATAGRAM - the
    unstable-RTT lever: it breaks per-client FIFO ordering on purpose, so
    the server's out-of-order window, the NACK path and the anti-flap grant
    persistence all get exercised. The victim is picked by local port
    (--delay-peer) or by connection order (--delay-ordinal: N = the Nth
    distinct client endpoint this relay has seen), whichever is configured -
    the ordinal exists precisely because a shim's ephemeral port is
    unknowable before it connects."""
    if not _delay_cfg or not _delay_cfg.delay_ms:
        return False
    if _delay_cfg.delay_dir not in ("both", direction):
        return False
    if _delay_cfg.delay_peer and client_ep[1] != _delay_cfg.delay_peer:
        return False
    if _delay_cfg.delay_ordinal and \
            _client_ord.get(client_ep) != _delay_cfg.delay_ordinal:
        return False
    ms = _delay_cfg.delay_ms
    if _delay_cfg.delay_jitter:
        ms += _rng.uniform(0, _delay_cfg.delay_jitter)
    _delay_q.append((now + ms / 1000.0, direction, client_ep, data))
    return True


def delay_flush(mappings, listen):
    """Forward held datagrams whose delay elapsed; entries for dead uplinks
    are dropped. With --delay-jitter the due order is arrival order (no
    longer FIFO per client) - that reordering is the point of the lever."""
    now = time.time()
    due = [e for e in _delay_q if e[0] <= now]
    if not due:
        return
    _delay_q[:] = [e for e in _delay_q if e[0] > now]
    for _, direction, ep, data in due:
        try:
            if direction == "up":
                up = mappings.get(ep)
                if up:
                    up.send(data)
            else:
                listen.sendto(data, ep)
        except OSError:
            pass


def blackout_should_drop(data, direction, now):
    """True inside an armed window: every DATA datagram on that leg is
    blackholed - a 100% packet-loss window (control frames always pass, so
    the seat and the heartbeat stay alive; only the sim stream is severed).
    --blackout-up severs client->efserver, --blackout-down efserver->client.
    While the window lasts the receiving side is blind to the holes (nothing
    arrives behind them); recovery must come from the S1/S2 lanes once
    traffic resumes: out-of-order arrivals NACK the backlog, and the
    sender's stall timer covers anything the window swallowed with no
    follower."""
    if not _blackout_cfg or not is_sr_data(data):
        return False
    arm = _blackout_cfg.blackout_up if direction == "up" else _blackout_cfg.blackout_down
    if not arm:
        return False
    start = _blackout_cfg.t0 + arm
    end = start + _blackout_cfg.blackout_ms / 1000.0
    if not (start <= now <= end):
        return False
    st = _blackout_state
    st["n"] += 1
    if now - st["last"] >= 1.0:
        st["last"] = now
        log(f"BLACKOUT dir={direction} count={st['n']} (100% DATA loss window)")
    return True


def parse_drop_args(argv):
    p = argparse.ArgumentParser(add_help=False)
    p.add_argument("--drop-every", type=int, default=0, metavar="K",
                   help="drop every Kth game DATA datagram (0 = off, default)")
    p.add_argument("--drop-pct", type=int, default=0, metavar="P",
                   help="drop each game DATA datagram independently with P%% "
                        "probability (0 = off). Unlike --drop-every, this "
                        "defeats proactive duplicate transmission (both "
                        "copies die with p^2), so it genuinely exercises the "
                        "NACK/stall recovery machinery; use --seed to pin")
    p.add_argument("--drop-dir", choices=("down", "up", "both"), default="down",
                   help="down = efserver->client (receiver-side loss), "
                        "up = client->efserver (sender-side loss); applies "
                        "to --drop-every and --drop-pct")
    p.add_argument("--drop-after", type=float, default=20.0, metavar="S",
                   help="arm the loss only S seconds after relay start")
    p.add_argument("--drop-skip", type=int, default=0, metavar="N",
                   help="start counting after N matching datagrams (skip warmup)")
    p.add_argument("--drop-peer", type=int, default=0, metavar="PORT",
                   help="only the shim on this local UDP port (0 = all)")
    p.add_argument("--drop-ordinal", type=int, default=0, metavar="N",
                   help="drop only for the Nth client to connect (1-based "
                        "connection order; 0 = all) - lets you arm the relay "
                        "before launching the games")
    p.add_argument("--listen-port", type=int, default=4380, metavar="P",
                   help="local UDP port to serve (default 4380; a second "
                        "instance with different drop options can serve "
                        "another port alongside the standing relay)")
    p.add_argument("--delay-peer", type=int, default=0, metavar="PORT",
                   help="hold datagrams for this client's local UDP port "
                        "(0 = all)")
    p.add_argument("--delay-ordinal", type=int, default=0, metavar="N",
                   help="hold datagrams for the Nth client to connect "
                        "(1-based connection order; 0 = all) - lets you arm "
                        "the relay before launching the games")
    p.add_argument("--delay-ms", type=int, default=0, metavar="MS",
                   help="hold every matching datagram MS milliseconds before "
                        "forwarding (0 = off) - the stage-2 experiment lever: "
                        "asymmetric latency to verify per-client grants")
    p.add_argument("--delay-dir", choices=("down", "up", "both"), default="down",
                   help="which direction to delay (default down)")
    p.add_argument("--delay-jitter", type=int, default=0, metavar="MS",
                   help="add uniform random 0..MS per held datagram on top "
                        "of --delay-ms (0 = off) - unstable-RTT lever: "
                        "reorders datagrams within a client stream on "
                        "purpose, exercising the server's out-of-order "
                        "window, the NACK path and grant anti-flap")
    p.add_argument("--seed", type=int, default=0, metavar="N",
                   help="RNG seed for --delay-jitter (0 = system entropy)")
    p.add_argument("--blackout-up", type=float, default=0.0, metavar="S",
                   help="arm a 100%% uplink DATA loss window at S seconds "
                        "after relay start (0 = off): every client->efserver "
                        "DATA datagram inside the window is blackholed, "
                        "control frames pass")
    p.add_argument("--blackout-down", type=float, default=0.0, metavar="S",
                   help="arm a 100%% downlink DATA loss window at S seconds "
                        "after relay start (0 = off): every "
                        "efserver->client DATA datagram inside the window is "
                        "blackholed, control frames pass")
    p.add_argument("--blackout-ms", type=int, default=3000, metavar="MS",
                   help="duration of the --blackout-up/--blackout-down "
                        "window (default 3000)")
    args, _ = p.parse_known_args(argv)
    return args


def main():
    global _drop_cfg, _pct_cfg, _delay_cfg, _blackout_cfg, _rng
    drop_args = parse_drop_args(sys.argv[1:])
    if drop_args.seed:
        _rng.seed(drop_args.seed)
    if drop_args.drop_pct:
        if not hasattr(drop_args, "t0"):
            drop_args.t0 = time.time()
        _pct_cfg = drop_args
        sel = (f"ordinal {drop_args.drop_ordinal}" if drop_args.drop_ordinal
               else f"peer {drop_args.drop_peer}" if drop_args.drop_peer
               else "all clients")
        log(f"random loss armed: {drop_args.drop_pct}% per DATA datagram "
            f"dir={drop_args.drop_dir} after {drop_args.drop_after:g}s "
            f"victim={sel} (defeats duplicate transmission; seed "
            f"{drop_args.seed or 'system'})")
    if drop_args.drop_every:
        drop_args.t0 = time.time()
        drop_args.counts = {}
        _drop_cfg = drop_args
        log(f"forced-loss injection armed: every {drop_args.drop_every} DATA "
            f"dir={drop_args.drop_dir} after {drop_args.drop_after:g}s "
            f"skip={drop_args.drop_skip} peer={drop_args.drop_peer or 'all'}")
    elif any(a.startswith("--drop") for a in sys.argv[1:]):
        log("drop options present but --drop-every is 0 - loss injection off")
    if drop_args.delay_ms:
        _delay_cfg = drop_args
        sel = (f"ordinal {drop_args.delay_ordinal}" if drop_args.delay_ordinal
               else f"peer {drop_args.delay_peer}" if drop_args.delay_peer
               else "all clients")
        jit = f" +0..{drop_args.delay_jitter} ms jitter" if drop_args.delay_jitter else ""
        log(f"delay injection armed: {drop_args.delay_ms} ms{jit} "
            f"dir={drop_args.delay_dir} victim={sel} (simulated slow link)")
    if drop_args.blackout_up or drop_args.blackout_down:
        if not hasattr(drop_args, "t0"):
            drop_args.t0 = time.time()
        _blackout_cfg = drop_args
        dirs = []
        if drop_args.blackout_up:
            dirs.append("up@%gs" % drop_args.blackout_up)
        if drop_args.blackout_down:
            dirs.append("down@%gs" % drop_args.blackout_down)
        log(f"blackout armed: 100% DATA loss {', '.join(dirs)} "
            f"for {drop_args.blackout_ms} ms (control frames pass)")
    listen_port = drop_args.listen_port

    t = threading.Thread(target=resolver_thread, name="wsl-resolver", daemon=True)
    t.start()

    waited = 0
    while not _first_ip.wait(5.0):
        waited += 5
        log(f"wsl ip not found yet - retrying (wsl.exe call also boots the VM; waited {waited} s)")

    wsl_ip = current_wsl_ip()

    listen = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        listen.bind(("127.0.0.1", listen_port))
    except OSError as exc:
        log(f"efserver relay: bind 127.0.0.1:{listen_port} failed ({exc}) - "
            f"another relay instance owns the port?")
        return
    listen.setblocking(False)
    no_reset(listen)
    # S3.2: the listen socket forwards server->client for EVERY member; a
    # fan-out burst (4 members x dup twins + re-streams) can overflow the
    # small default UDP send buffer, and the sendto below swallows EAGAIN -
    # a silent multi-member drop that looks exactly like real loss. Give
    # both directions buffers that cannot fill at these rates.
    listen.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 262144)
    listen.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 262144)

    mappings = {}          # client_ep -> uplink socket (connected to WSL:4380)
    uplink_by_fd = {}      # uplink fileno -> client_ep
    last_seen = {}         # client_ep -> monotonic time
    log(f"efserver relay: 127.0.0.1:{listen_port} -> {wsl_ip}:4380")

    while True:
        now = time.time()

        try:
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

            # forward held datagrams whose delay elapsed (short poll while
            # any are pending so the select timeout cannot lag them)
            delay_flush(mappings, listen)
            sel_timeout = 0.02 if _delay_q else 1.0
            rl, _, _ = select.select(
                [listen] + list(mappings.values()), [], [], sel_timeout)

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
                        up.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 262144)
                        up.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 262144)
                        up.connect((wsl_ip, WSL_PORT))
                        mappings[ep] = up
                        uplink_by_fd[up.fileno()] = ep
                        _client_ord.setdefault(ep, len(_client_ord) + 1)
                        log(f"efserver relay: new client {ep} "
                            f"(ordinal {_client_ord[ep]})")
                    last_seen[ep] = now
                    if not blackout_should_drop(data, "up", now) \
                            and not drop_should_drop(data, ep, "up", now) \
                            and not pct_should_drop(data, ep, "up", now) \
                            and not delay_hold(data, ep, "up", now):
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
                        if drop_should_drop(data, ep, "down", now) \
                                or blackout_should_drop(data, "down", now) \
                                or pct_should_drop(data, ep, "down", now) \
                                or delay_hold(data, ep, "down", now):
                            continue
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
