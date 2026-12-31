#!/usr/bin/env python3
"""Read-only territory 561 LGB layout probe (Palace of the Dead f1c1)."""
import re, sys
from jumbo_layout import DEFAULT_ROOT, SqPack, parse_lgb

BASE = "bg/ffxiv/fst_f1/cnt/f1c1/level/"
NAMES = ("bg.lgb", "planmap.lgb", "planevent.lgb", "planlive.lgb")
KEY = re.compile(r"room|floor|walk|entr|exit|start|goal|door|gate|portal|warp|stair|clear|spawn|trans", re.I)

def pstr(p):
    return "(" + ",".join(f"{v:.2f}" for v in p) + ")"

def main():
    pack = SqPack(sys.argv[1] if len(sys.argv) > 1 else DEFAULT_ROOT)
    names = NAMES + tuple(f"{n}_{i:03d}.lgb" for n in ("bg", "planmap", "planevent", "planlive") for i in range(1, 4))
    for name in names:
        path = BASE + name
        data = pack.read(path)
        if not data:
            continue
        groups = parse_lgb(data)
        if not groups:
            print(f"LGB {path}: no LGB1 groups")
            continue
        for gi, (_, gname, es) in enumerate(groups):
            types = {}
            for e in es:
                types[e["type"]] = types.get(e["type"], 0) + 1
            print(f'LGB {path} g{gi} "{gname}" n={len(es)} types={types}')
            if not es:
                continue
            xs, ys, zs = zip(*(e["pos"] for e in es))
            print(f'  bbox={pstr((min(xs), min(ys), min(zs)))}..{pstr((max(xs), max(ys), max(zs)))}')
            for e in es:
                pathval = e.get("model") or e.get("path") or ""
                label = e.get("name") or ""
                if not (pathval or e["type"] <= 6 or e["type"] == 45 or KEY.search(f'{gname} {label} {pathval}')):
                    continue
                extra = f' path="{pathval}"' if pathval else ""
                if e["type"] == 45:
                    extra += f' base={e.get("base_id", 0)} bound={e.get("bound", 0)} linked={e.get("linked", 0)}'
                print(f'  t={e["type"]} id={e["id"]} name="{label}" pos={pstr(e["pos"])}{extra}')

if __name__ == "__main__":
    main()
