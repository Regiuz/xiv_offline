#!/usr/bin/env python3
"""Read-only Deep Dungeon (Palace of the Dead) EXH/EXD scan; stdlib only."""
import struct, sys, re
from jumbo_layout import DEFAULT_ROOT, SqPack


def u16be(b, o): return struct.unpack_from(">H", b, o)[0]
def u32be(b, o): return struct.unpack_from(">I", b, o)[0]


def pages(pack, name):
    """List (page_id, decompressed bytes, is_english) for a sheet's pages.
    English page preferred; falls back to non-localized page when absent."""
    low = name.lower()
    exh = pack.read(f"exd/{low}.exh")
    if not exh or len(exh) < 0x20: return None
    ncol, npage = u16be(exh, 8), u16be(exh, 10)
    pt = 0x20 + 4 * ncol
    out = []
    for i in range(npage):
        o = pt + 8 * i
        if o + 4 > len(exh): break
        pg = u32be(exh, o)
        en = pack.read(f"exd/{low}_{pg}_en.exd")
        d = en or pack.read(f"exd/{low}_{pg}.exd")
        if d: out.append((pg, d, bool(en)))
    return out


def rows_of(pgbytes):
    return sum(u32be(d, 8) // 8 for _, d, _ in pgbytes if len(d) >= 12)


def hits(pgbytes, needle):
    if not pgbytes: return 0
    n = needle.lower().encode()
    return sum(d.lower().count(n) for _, d, _ in pgbytes)


pack = SqPack(sys.argv[1] if len(sys.argv) > 1 else DEFAULT_ROOT)

dd = ("DeepDungeon DeepDungeonItem DeepDungeonFloorEffect DeepDungeonRoom DeepDungeonEquipment "
      "DeepDungeonFloor DeepDungeonDanger DeepDungeonObjective DeepDungeonScore "
      "DeepDungeonTracker DeepDungeonMap5X DeepDungeonTrap").split()
found = [s for s in dd if pack.read(f"exd/{s.lower()}.exh")]
print(f"EXH DeepDungeon {len(found)}/{len(dd)}; missing={','.join(s for s in dd if s not in found) or 'none'}")
print("EXH DeepDungeon available:", ",".join(found) or "none")

needles = ["Palace of the Dead", "Tam-Tara", "pomander", "Gelmorran", "aetherpool"]

def summary(pgbytes):
    if pgbytes is None: return "none"
    en = sum(1 for _, _, e in pgbytes if e)
    c = " ".join(f"{n}={hits(pgbytes, n)}" for n in needles)
    return f"pages={len(pgbytes)}(en={en},base={len(pgbytes)-en}) rows={rows_of(pgbytes)} | {c}"

for s in found:
    print(f"DD {s}: {summary(pages(pack, s))}")

ctrls = "ContentFinderCondition InstanceContent PlaceName TerritoryType ClassJob".split()
search = ctrls + ["Item", "BNpcName", "Quest"]
print("EXH:", " ".join(f"{s}={int(bool(pack.read(f'exd/{s.lower()}.exh')))}" for s in search))
sheets = {s: pages(pack, s) for s in search}
for needle in needles:
    print(f"'{needle}':", " ".join(
        f"{s}={'none' if sheets[s] is None else hits(sheets[s], needle)}" for s in search))


def rows(name):
    for _, d, _ in pages(pack, name) or []:
        for i in range(32, 32 + u32be(d, 8), 8):
            rid, off = struct.unpack_from(">II", d, i)
            yield rid, d[off + 6:off + 6 + u32be(d, off)]

ic = [rid for rid, p in rows("InstanceContent") if b"palace of the dead" in p.lower()]
print("InstanceContent Palace of the Dead rows:", ",".join(map(str, ic)) or "none")
target_ids = {164, *range(561, 571)}
tt = {}
for rid, p in rows("TerritoryType"):
    m = re.search(rb"(?:ffxiv|ex1)/[A-Za-z0-9_./-]+", p)
    bg = m.group(0).decode() if m else ""
    if rid not in target_ids and not any(x in bg for x in ("/deep/", "/dun/", "/e3")):
        continue
    lvl = "bg/" + bg.rsplit("/", 1)[0] + "/bg.lgb" if bg else ""
    tt[rid] = (bg, lvl, bool(lvl and pack.read(lvl)))
for rid in sorted(target_ids | set(tt)):
    if rid not in tt:
        print(f"TerritoryType {rid}: missing row")
        continue
    bg, lvl, ok = tt[rid]
    print(f"TerritoryType {rid}: bg={bg or '?'} level={lvl or '?'} present={ok}")


def be_offsets(buf, fmt, val):
    needle = struct.pack(fmt, val)
    out, i = [], buf.find(needle)
    while i != -1:
        out.append(i)
        i = buf.find(needle, i + 1)
    return out


# ContentFinderCondition -> InstanceContentId crosslink (BE u16/u32)
instance_ids = range(60001, 60006)
cfc_rows = list(rows("ContentFinderCondition"))
cfc_matches = []
for rid, p in cfc_rows:
    for n in instance_ids:
        for fmt, bits in ((">H", 16), (">I", 32)):
            for off in be_offsets(p, fmt, n):
                cfc_matches.append((n, bits, rid, off, p))
for n, bits, rid, off, _ in cfc_matches:
    print(f"CFC InstanceContentId={n} u{bits}BE row={rid} offset={off}")
if not cfc_matches:
    print("CFC 60001..60005: no matches")

# TerritoryType 561 candidate links to instance ids or matched finder rows
tt561 = next((p for rid, p in rows("TerritoryType") if rid == 561), None)
if tt561 is None:
    print("TerritoryType 561 candidate links: missing row")
else:
    links = []
    for n in instance_ids:
        for fmt, bits in ((">H", 16), (">I", 32)):
            for off in be_offsets(tt561, fmt, n):
                links.append(f"InstanceId={n}/u{bits}@{off}")
    for cid in sorted({rid for _, _, rid, _, _ in cfc_matches}):
        for fmt, bits in ((">H", 16), (">I", 32)):
            for off in be_offsets(tt561, fmt, cid):
                links.append(f"CFCrow={cid}/u{bits}@{off}")
    print("TerritoryType 561 candidate links:", ",".join(links) or "none")

# instance 60001 <-> TerritoryType 561 crosslink inside matched finder rows
for n, bits, rid, off, p in cfc_matches:
    if n == 60001:
        t561 = [f"u{b}@{o}" for fmt, b in ((">H", 16), (">I", 32))
                for o in be_offsets(p, fmt, 561)]
        print(f"Crosslink instance60001 CFCrow={rid}: TerritoryType561={','.join(t561) or 'none'}")
