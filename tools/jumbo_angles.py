#!/usr/bin/env python3
"""Read-only reel probe: unique degree floats and int16 multiples of 36."""
import math, struct, sys
from jumbo_layout import SqPack, DEFAULT_ROOT, i32
REELS = (
    ("reel3", "bg/ffxiv/wil_w1/shared/for_bg/sgbg_w1eb_l1_reel3.sgb"),
    ("reel4", "bg/ffxiv/wil_w1/shared/for_bg/sgbg_w1eb_l1_reel4.sgb"),
)
DEG_MIN, DEG_MAX = 6.31, 3600.0
def inb(b, o, n=4): return 0 <= o and o + n <= len(b)
def inline_bytes(b, to):
    if not inb(b, to, 28): return None
    doff, dlen = to + i32(b, to + 20), i32(b, to + 24)
    return b[doff:doff + dlen] if dlen >= 0 and inb(b, doff, dlen) else None
def floats(data):
    out = set()
    for p in range(max(0, len(data) - 3)):
        v = struct.unpack_from("<f", data, p)[0]
        if math.isfinite(v) and DEG_MIN <= abs(v) <= DEG_MAX: out.add(round(v, 3))
    return sorted(out)
def shorts(data):
    out = set()
    for p in range(max(0, len(data) - 1)):
        v = struct.unpack_from("<h", data, p)[0]
        if DEG_MIN <= abs(v) <= DEG_MAX and v % 36 == 0: out.add(v)
    return sorted(out)
pack = SqPack(sys.argv[1] if len(sys.argv) > 1 else DEFAULT_ROOT)
missing = False
for reel, path in REELS:
    b = pack.read(path)
    if not b: print(f"{reel}: MISSING"); missing = True; continue
    sc = [i32(b, 0x14 + 4*i) for i in range(17)]
    fo = 0x14 + sc[4]; tf = fo + i32(b, fo); cnt = i32(b, fo + 4)
    for i in range(min(cnt, 1000)):
        to = tf + 44*i
        if not inb(b, to, 44): break
        o = to + i32(b, to + 4); name = b[o:].split(b"\0", 1)[0].decode("utf-8", "replace") if inb(b, o, 1) else ""
        data = inline_bytes(b, to)
        if data is None: continue
        fl, si = floats(data), shorts(data)
        if not (fl or si): continue
        parts = []
        if fl: parts.append("f " + " ".join(f"{v:.3f}" for v in fl))
        if si: parts.append("i " + " ".join(str(v) for v in si))
        print(f"{reel}/{name}: " + " | ".join(parts))
if missing: raise SystemExit(1)
