#!/usr/bin/env python3
"""Dump raw bytes of battlegrounds_x2.exe around the H1 hook site (VA 0x439860-0x4398A8)
by mapping RVA -> file offset through the PE section table."""
import struct
import sys

EXE = r"C:\Games\Star Wars Galactic Battlegrounds\Game\battlegrounds_x2.exe"
data = open(EXE, "rb").read()
print("exe size", len(data))

e_lfanew = struct.unpack_from("<I", data, 0x3C)[0]
assert data[e_lfanew:e_lfanew + 4] == b"PE\0\0", "not PE"
nsec = struct.unpack_from("<H", data, e_lfanew + 6)[0]
opt_size = struct.unpack_from("<H", data, e_lfanew + 20)[0]
sec_off = e_lfanew + 24 + opt_size
image_base = struct.unpack_from("<I", data, e_lfanew + 24 + 28)[0]
print(f"image base {image_base:08X}  sections {nsec}")

sections = []
for i in range(nsec):
    off = sec_off + i * 40
    name = data[off:off + 8].rstrip(b"\0").decode()
    vsize, va, rsize, roff = struct.unpack_from("<IIII", data, off + 8)
    sections.append((name, va, vsize, roff, rsize))
    print(f"  {name:8} VA {va:08X} VS {vsize:06X} raw {roff:06X} RS {rsize:06X}")


def rva_to_off(rva):
    for name, va, vsize, roff, rsize in sections:
        if va <= rva < va + max(vsize, rsize):
            return roff + (rva - va)
    return None


def dump(lo, hi):
    for rva in range(lo, hi, 16):
        off = rva_to_off(rva)
        if off is None:
            continue
        chunk = data[off:off + 16]
        hexs = " ".join(f"{b:02X}" for b in chunk)
        print(f"{rva:08X} (+{off:06X})  {hexs}")


print("=== RVA 0x39860-0x398B0 (CommOut GTD send region) ===")
dump(0x39860, 0x398B0)
print("=== RVA 0x39970-0x39990 (non-GTD site) ===")
dump(0x39970, 0x39990)
print("=== RVA 0x38AF0-0x38B40 (StoreForResend prologue) ===")
dump(0x38AF0, 0x38B40)
print("=== RVA 0x38DC0-0x38E00 (SendStoredMessages prologue) ===")
dump(0x38DC0, 0x38E00)
