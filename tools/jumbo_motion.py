#!/usr/bin/env python3
"""Read-only probe: reel1/3-6 SGB timeline inline-binary byte comparison.

For each SGB timeline the inline binary is read at to+i32(to+20) for
i32(to+24) bytes. Same-size timelines are compared byte-for-byte; only
differing positions with their numeric byte values (max 18) are shown,
plus exact matches. Heuristic rotation/keyframe guesses are gone.
SGSettings slot mapping is kept. reel3/reel4 (nested under reel1) included.
"""
import sys
from jumbo_layout import SqPack, DEFAULT_ROOT, i32, u32
WANT = ["w_t_r_def", "w_t_r_pop", "w_t_r_pop_0"] + [f"w_t_r_{i:02d}" for i in range(9)]
REEL = "bg/ffxiv/wil_w1/shared/for_bg/sgbg_w1eb_l1_reel{}.sgb"
MAX_DIFFS = 18
def inb(b, o, n=4): return 0 <= o and o + n <= len(b)
def name_at(b, to, rel):
    o = to + rel
    return b[o:].split(b"\0", 1)[0].decode("utf-8", "replace") if inb(b, o, 1) else ""
def sghint(b, sg, by_member):
    if not inb(b, sg, 1): return "sg=?"
    slots = []
    for off in range(5, 19):
        if not inb(b, sg + off, 1): break
        v = b[sg + off]
        slots.append(f"{off}:{v}->{by_member.get(v, '?')}")
    return "sg5_18=[" + ", ".join(slots) + "]"
def pop0line(b, sg, by_member, tls):
    ids = sorted({t["member"] for t in tls if t["name"] == "w_t_r_pop_0"})
    hits = []
    for off in range(5, 19):
        if not inb(b, sg + off, 1): break
        v = b[sg + off]
        if by_member.get(v) == "w_t_r_pop_0":
            hits.append(f"{off}:{v}")
    return f"pop_0 member_id={ids} sg_slots(0={by_member.get(0,'?')},9={by_member.get(9,'?')}) hits=[{', '.join(hits)}]"
def inline_bytes(b, to):
    if not inb(b, to, 28): return None
    doff = to + i32(b, to + 20)
    dlen = i32(b, to + 24)
    if dlen < 0 or not inb(b, doff, dlen): return None
    return b[doff:doff + dlen]
def cmp_bytes(a, c):
    diffs = [(p, a[p], c[p]) for p in range(len(a)) if a[p] != c[p]]
    if not diffs:
        return f"exact bytes={len(a)}"
    shown = ", ".join(f"0x{p:x}:{va}#{vc}" for p, va, vc in diffs[:MAX_DIFFS])
    more = f" (+{len(diffs) - MAX_DIFFS} more)" if len(diffs) > MAX_DIFFS else ""
    return f"len={len(a)} diffs={len(diffs)} [{shown}]{more} (a#b byte values)"
pack = SqPack(sys.argv[1] if len(sys.argv) > 1 else DEFAULT_ROOT)
for n in (1, 3, 4, 5, 6):
    b = pack.read(REEL.format(n))
    if not b: print(f"reel{n}: MISSING"); continue
    sc = [i32(b, 0x14 + 4*i) for i in range(17)]; fo = 0x14 + sc[4]; tf = fo + i32(b, fo); cnt = i32(b, fo + 4); found = []
    tls = []
    for i in range(min(cnt, 1000)):
        to = tf + 44*i
        if not inb(b, to, 44): break
        nm = name_at(b, to, i32(b, to + 4))
        tls.append({"to": to, "member": u32(b, to), "id": u32(b, to + 28), "name": nm,
                    "bcnt": i32(b, to + 12), "data": inline_bytes(b, to)})
    by_member = {}
    for t in tls: by_member.setdefault(t["member"], t["name"])
    sg = 0x14 + sc[8]
    print(f"reel{n} size={len(b)} tl_count={cnt} {sghint(b, sg, by_member)}")
    print(f"  {pop0line(b, sg, by_member, tls)}")
    targets = []
    for t in tls:
        if t["name"] not in WANT: continue
        targets.append(t); found.append(t["name"])
        d = t["data"]
        dlen = "?" if d is None else str(len(d))
        print(f"  {t['name']}: member={t['member']} id={t['id']} binders={t['bcnt']} inline_len={dlen}")
    for i, a in enumerate(targets):
        for c in targets[i+1:]:
            if a["data"] is None or c["data"] is None: continue
            if len(a["data"]) != len(c["data"]):
                print(f"  {a['name']} vs {c['name']}: size_mismatch {len(a['data'])}!={len(c['data'])}")
                continue
            print(f"  {a['name']} vs {c['name']}: {cmp_bytes(a['data'], c['data'])}")
    print("  missing_names=" + ",".join(w for w in WANT if w not in found))
