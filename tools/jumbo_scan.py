#!/usr/bin/env python3
"""Scan Gold Saucer LGB directory dh=157529be, all siblings, all layers."""
import math
import sys
from jumbo_layout import (DEFAULT_ROOT, SqPack, TYPE_NAMES, f32, i32,
                          inspect_sgb, pathstr, posstr, relstr, u32)

TARGET_DH = 0x157529BE
TARGET_FH = 0x2A9A998D
ANCHOR_POS = {
    "cashier": (126.42, 12.95, -20.25),
    "broker": (122.86, 12.99, -9.37),
}
CASHIER = ANCHOR_POS["cashier"]
RADIUS = 500.0
EVENT_U32_OFFSETS = (48, 52, 56, 60, 64, 68)


def hdist(a, b):
    return math.hypot(a[0] - b[0], a[2] - b[2])


def parse_layers(data):
    """Parse LGB1 groups, skipping malformed layers."""
    if not data or len(data) < 36 or data[:4] != b"LGB1":
        return []
    layers = []
    try:
        gcount = max(0, min(i32(data, 32), 4096))
    except Exception:
        return []
    for gi in range(gcount):
        try:
            goto = 36 + gi * 4
            if goto + 4 > len(data):
                break
            goff = 36 + i32(data, goto)
            if goff < 0 or goff + 52 > len(data):
                continue
            gname = relstr(data, goff, i32(data, goff + 4))
            ebase = goff + i32(data, goff + 8)
            ecount = max(0, min(i32(data, goff + 12), 100000))
            if ecount and (ebase < 0 or ebase + ecount * 4 > len(data)):
                continue
            entries = []
            bad = False
            for ei in range(ecount):
                eo = ebase + ei * 4
                if eo < 0 or eo + 4 > len(data):
                    bad = True
                    break
                eoff = ebase + i32(data, eo)
                if eoff < 0 or eoff + 48 > len(data):
                    bad = True
                    break
                typ = i32(data, eoff)
                e = {
                    "type": typ,
                    "id": u32(data, eoff + 4),
                    "name": relstr(data, eoff, i32(data, eoff + 8)),
                    "pos": (f32(data, eoff + 12), f32(data, eoff + 16),
                            f32(data, eoff + 20)),
                    "group": gname,
                }
                if typ == 1 and eoff + 80 <= len(data):
                    e["model"] = pathstr(data, eoff, i32(data, eoff + 48))
                elif typ == 6 and eoff + 52 <= len(data):
                    # SharedGroup path is the relative string offset at +48.
                    e["path"] = pathstr(data, eoff, i32(data, eoff + 48))
                elif typ == 45:
                    if eoff + 68 <= len(data):
                        e["base_id"] = u32(data, eoff + 48)
                    if eoff + 72 <= len(data):
                        e["u32s"] = [u32(data, eoff + off)
                                     for off in EVENT_U32_OFFSETS]
                entries.append(e)
            if bad:
                continue
            layers.append((u32(data, goff), gname, entries))
        except Exception:
            continue
    return layers


def read_lgb(pack, locs):
    for loc in locs:
        try:
            data = pack._read_dat(*loc)
        except Exception:
            continue
        if data and data[:4] == b"LGB1":
            return data
    return None


def main():
    pack = SqPack(sys.argv[1] if len(sys.argv) > 1 else DEFAULT_ROOT)
    pack._load_category(2)
    keys = sorted(((dh, fh) for dh, fh in pack.entries if dh == TARGET_DH),
                  key=lambda k: (k[1] != TARGET_FH, k[1]))
    if not keys:
        print(f"LGB dh={TARGET_DH:08x} no sibling files")
        return
    sgb_cache = {}
    sgb_seen = set()
    for dh, fh in keys:
        data = read_lgb(pack, pack.entries[(dh, fh)])
        if data is None:
            continue
        layers = parse_layers(data)
        near = []
        for _gh, _gname, entries in layers:
            for e in entries:
                d = hdist(e["pos"], CASHIER)
                if d <= RADIUS:
                    near.append((d, e))
        near.sort(key=lambda x: x[0])
        shown = [(d, e) for d, e in near
                 if "reel" in (e.get("path") or e.get("model") or "").lower()
                 or "loto" in (e.get("path") or e.get("model") or "").lower()
                 or (e["type"] == 45 and d <= 35.0)]
        print(f"LGB dh={dh:08x} fh={fh:08x} "
              f"layers={len(layers)} near={len(near)} shown={len(shown)}")
        for d, e in shown:
            typ = e["type"]
            path = e.get("path") or e.get("model") or ""
            tname = TYPE_NAMES.get(typ, str(typ))
            u32s = ""
            if typ == 45 and "u32s" in e:
                u32s = " u32=" + " ".join(
                    f"{off}:{val}" for off, val in
                    zip(EVENT_U32_OFFSETS, e["u32s"]))
            print(f'  id={e["id"]} type={tname} name="{e["name"]}" '
                  f'pos={posstr(e["pos"])} path="{path}" '
                  f'group="{e["group"]}" d={d:.2f}{u32s}')
            if typ == 6:
                key = path.lower()
                if key not in sgb_seen:
                    sgb_seen.add(key)
                    inspect_sgb(pack, path, sgb_cache, indent="    ")


if __name__ == "__main__":
    main()
