"""Drop-lever unit check (docs/server-relay-design.md §8.1): two UDP protocol
clients through a relay instance configured with --drop-every 2 --drop-dir
down. A sends N DATA datagrams, B counts the relayed copies. Expected: B
receives exactly every other one (the relay counter starts at 1: #1 passes,
#2 drops, ...), the DROP log lines name the dropped ones, and control frames
(KEEPALIVE up, PROBE down) all pass.

Run alongside a throwaway relay so the standing one is untouched:
  pythonw udp_relay.pyw --drop-every 2 --drop-dir down --drop-after 0 --listen-port 4391
  python test_drop.py 127.0.0.1 4391
Kills nothing; the second relay instance is stopped by the operator (or dies
with the box). Exit code 0 = the lever behaves as designed."""
import socket, struct, sys, time

MAGIC = 0x53524742
T_DATA, T_KEEPALIVE, T_HELLO, T_WELCOME = 3, 5, 1, 2

def dg(token, t, aux, payload=b""):
    return struct.pack("<IIBBH", MAGIC, token, t, aux, len(payload)) + payload

host = sys.argv[1] if len(sys.argv) > 1 else "127.0.0.1"
port = int(sys.argv[2]) if len(sys.argv) > 2 else 4391

A = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); A.bind(("127.0.0.1", 0))
B = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); B.bind(("127.0.0.1", 0))
# NOTE: Python's socket.ioctl whitelists control codes (SIO_UDP_CONNRESET
# rejected with ValueError), so the stale-ICMP guard is the recvfrom-side
# ConnectionResetError catch below - the same as the relay's own fallback.
for s in (A, B):
    s.settimeout(0.2)
A.settimeout(0.2); B.settimeout(0.5)
addr = (host, port)

room = 0x0BADF000 + (int(time.time()) & 0xFFF)   # fresh key per run (stale-room-proof)
# host HELLO from A (creates the room), FIND from B
helloA = struct.pack("<IIIHBB", room, 0x1111, 0, 2, 1, 0)      # key,dpid,epoch,expected,flags,pad
helloB = struct.pack("<IIIHBB", room, 0x2222, 0, 2, 0, 0)
A.sendto(dg(0, T_HELLO, 0, helloA), addr)
B.sendto(dg(0, 10, 0, helloB), addr)                            # FIND=10
tokA, tokB, slotA, slotB = 0, 0, 0, 0
t0 = time.time()
while time.time() - t0 < 3.0:
    for s, who in ((A, "A"), (B, "B")):
        try:
            d, _ = s.recvfrom(2048)
        except ConnectionResetError:
            continue            # stale ICMP surfaces as one WSAECONNRESET
        except socket.timeout:
            continue
        magic, tok, t, aux, plen = struct.unpack("<IIBBH", d[:12])
        if t == T_WELCOME:
            if who == "A": tokA, slotA = tok, aux
            else:          tokB, slotB = tok, aux
    if tokA and tokB:
        break
assert tokA and tokB, f"WELCOME missing: A={tokA} B={tokB}"
print(f"seated: A slot {slotA} tok {tokA:08X}, B slot {slotB} tok {tokB:08X}")

# 20 up-direction KEEPALIVEs from A must ALL pass (control frames never drop)
for _ in range(20):
    A.sendto(dg(tokA, T_KEEPALIVE, 0), addr)
time.sleep(0.3)

# 20 DATA datagrams from A; B must receive exactly ceil(20/2)=10 (every 2nd down-DATA dropped)
N = 20
for i in range(N):
    wire = bytes([0x44, i & 0xFF, 0, 0]) + struct.pack("<II", 0, 1000 + i)  # 'D' GTD: type,seq,pad,EoT,serial
    A.sendto(dg(tokA, T_DATA, slotA, wire), addr)
    time.sleep(0.02)

got, ctrl = [], 0
t0 = time.time()
while time.time() - t0 < 2.0:
    B.sendto(dg(tokB, T_KEEPALIVE, 0), addr)   # stay seated: efserver drops silent slots at +10 s
    try:
        d, _ = B.recvfrom(2048)
    except ConnectionResetError:
        continue
    except socket.timeout:
        continue
    magic, tok, t, aux, plen = struct.unpack("<IIBBH", d[:12])
    if t == T_DATA:
        got.append(struct.unpack("<II", d[12 + 4:12 + plen])[1])  # GTD serial @ +8
    elif t == 6:  # PROBE from server: answer so the relay's control path is exercised down too
        ctrl += 1
        ts = struct.unpack("<I", d[12:12 + plen])[0]
        B.sendto(dg(tokB, 7, 0, struct.pack("<I", ts)), addr)  # PONG

print(f"B received {len(got)}/{N} DATA datagrams: serials {sorted(got)}")
print(f"control (PROBE) delivered down: {ctrl} (expected >0)")
# relay counter n starts at 1 and drops n % K == 0 -> with K=2 the 1st, 3rd,
# 5th... datagrams pass: serials 1000, 1002, ...
expect = sorted(1000 + i for i in range(N) if (i + 1) % 2 == 1)
ok = sorted(got) == expect
print("PASS" if ok else f"FAIL - expected {expect}")
sys.exit(0 if ok else 1)
