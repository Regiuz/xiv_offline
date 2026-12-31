#!/usr/bin/env python3
"""Read-only root.exl/EObj EXD probe; numeric columns decoded big-endian."""
import re, struct
from jumbo_layout import SqPack, DEFAULT_ROOT

def u16(b, o): return struct.unpack_from(">H", b, o)[0]
def u32(b, o): return struct.unpack_from(">I", b, o)[0]

ROWS = (2005058, 2005059)
NUM = {1:("bool","?"),2:("i8","b"),3:("u8","B"),4:("i16","h"),5:("u16","H"),6:("i32","i"),7:("u32","I"),8:("f32","f")}
def exh(b):
    ncol, npage, o = u16(b,8), u16(b,10), 0x20
    cols = [(u16(b,o+4*i), u16(b,o+4*i+2)) for i in range(ncol)]
    o += 4*ncol
    return cols, [u32(b,o+8*i) for i in range(npage)]
def rows(b):
    if not b or b[:4] != b"EXDF": return {}
    idx, base = u32(b,8), 0x20 + u32(b,8)
    ents = [struct.unpack_from(">II", b, 0x20 + i*8) for i in range(idx//8)]
    sh = base if not ents or min(o for _,o in ents) < base else 0
    return {rid: sh+off for rid,off in ents if sh+off+6 <= len(b)}
def nums(b, row, cols):
    out = []
    for n, (typ, off) in enumerate(cols):
        if typ not in NUM: continue
        name, fmt = NUM[typ]
        v = (b[row+6+off] != 0) if fmt == "?" else struct.unpack_from(">"+fmt,b,row+6+off)[0]
        out.append(f"{n}:{name}={v}")
    return " ".join(out)
pack = SqPack(DEFAULT_ROOT)
exl = re.findall(rb"exd/[A-Za-z0-9_/]+\.exh", pack.read("exd/root.exl") or b"")
for p in sorted(set(exl)):
    if re.search(rb"gimmick|state|eobj|lottery", p, re.I): print("EXL", p.decode())
eh = pack.read("exd/eobj.exh")
if not eh: print("eobj.exh missing"); raise SystemExit
cols, pages = exh(eh); found = set()
for start in pages:
    for suf in ("_en", ""):
        data = pack.read(f"exd/eobj_{start}{suf}.exd")
        if not data: continue
        ro = rows(data)
        for rid in ROWS:
            if rid in ro and rid not in found:
                print(f"ROW {rid} {nums(data,ro[rid],cols)}"); found.add(rid)
for rid in ROWS:
    if rid not in found: print(f"ROW {rid} NOT_FOUND")
