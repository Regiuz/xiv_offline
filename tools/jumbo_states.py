#!/usr/bin/env python3
"""Read-only SGB state/action probe for reel1-6 and nested reel SGBs."""
import posixpath, re, sys
from jumbo_layout import SqPack, DEFAULT_ROOT, i32, u32
KW = re.compile(rb"state|action|reel", re.I)
STR = re.compile(rb"[ -~]{4,}")
SGB = re.compile(rb"[A-Za-z0-9_./\\-]+\.sgb", re.I)
REEL = re.compile(rb"reel\d+\.sgb$", re.I)
def reel_path(n):
    return f"bg/ffxiv/wil_w1/shared/for_bg/sgbg_w1eb_l1_reel{n}.sgb"
def resolve_ref(pack, parent, raw):
    raw = raw.replace("\\", "/")
    cands = []
    for c in (raw, posixpath.join(posixpath.dirname(parent), raw)):
        c = posixpath.normpath(c).lstrip("/")
        if c not in cands: cands.append(c)
    for c in cands:
        if pack.read(c): return c
    return None
def probe(pack, p, b):
    sc = [i32(b, 0x14+i*4) for i in range(17)]
    print(f"\n{p} size={len(b)} scene=" + ",".join(f"{i}:{v}" for i,v in enumerate(sc)))
    so = 0x14 + sc[4]; tf = so + i32(b, so); cnt = i32(b, so+4)
    for i in range(max(0, min(cnt, 10000))):
        to = tf + i*44
        if to+44 > len(b): break
        nm = b[to+i32(b,to+4):].split(b"\0",1)[0].decode("utf-8","replace")
        print(f"TL member={u32(b,to)} id={u32(b,to+28)} auto={b[to+32]} loop={b[to+33]} collision={i32(b,to+36)} name={nm!r}")
    ids = sorted({m.group().decode("ascii") for m in STR.finditer(b) if KW.search(m.group())})
    print("idents=" + " | ".join(ids))
    for i, o in enumerate(sc[:13]):
        c = b[0x14+o:0x14+o+256] if 0 < o and 0x14+o < len(b) else b""
        h = sorted({m.group().decode("ascii") for m in STR.finditer(c) if KW.search(m.group())})
        if b"SGAction" in c or h: print(f"scene[{i}] off={o:#x} hits={h[:8]}")
    refs = []
    for m in SGB.finditer(b):
        if not REEL.search(m.group()): continue
        raw = m.group().decode("ascii", "replace")
        r = resolve_ref(pack, p, raw)
        if r and r not in refs: refs.append(r)
    return refs
pack = SqPack(sys.argv[1] if len(sys.argv) > 1 else DEFAULT_ROOT)
todo = [reel_path(n) for n in range(1, 7)]
seen = set()
while todo:
    p = todo.pop(0)
    if p in seen: continue
    seen.add(p)
    b = pack.read(p)
    if not b: print(f"{p}: MISSING"); continue
    for r in probe(pack, p, b):
        if r not in seen: todo.append(r)
