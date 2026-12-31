#!/usr/bin/env python3
"""Read-only FFXIV 3.3 SqPack probe for Gold Saucer (territory 144).

Finds the cashier/broker layouts, nearby SharedGroup + EventObject entries,
and reel-related SGB timelines. Stdlib only; no files are modified.
"""
import math
import re
import struct
import sys
import zlib
from pathlib import Path

DEFAULT_ROOT = r"F:/client3.3/game/sqpack/ffxiv"
TERRITORY_ID = 144
ANCHORS = {5420014: "cashier", 4981824: "broker"}
KNOWN_BG = [
    "bg/ffxiv/w_kov/w_kov_b1.lgb",
    *[f"bg/ffxiv/w_kov/w_kov_b{i}.lgb" for i in range(2, 10)],
    "bg/ffxiv/w_kov/w_kov.lgb",
]
RADIUS = 25.0
MAX_NEAR = 12
REEL_RE = re.compile(r"reel|slot|spin|drum|symbol|wheel", re.I)
REEL_PATH_RE = re.compile(r"reel|loto", re.I)
CATEGORY = {"bgcommon": 0x01, "bg": 0x02, "exd": 0x0A}
TYPE_NAMES = {1: "BG", 6: "SharedGroup", 45: "EventObject"}


def u16(b, o):
    return struct.unpack_from("<H", b, o)[0]


def i32(b, o):
    return struct.unpack_from("<i", b, o)[0]


def u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def f32(b, o):
    return struct.unpack_from("<f", b, o)[0]


def i8(b, o):
    return struct.unpack_from("<b", b, o)[0]


def cstr(b, o):
    if o < 0 or o >= len(b):
        return ""
    end = b.find(b"\0", o, min(len(b), o + 512))
    if end < 0:
        end = min(len(b), o + 256)
    return b[o:end].decode("utf-8", "replace")


def relstr(b, base, rel):
    if rel == 0:
        return ""
    return cstr(b, base + rel)


def pathstr(b, base, rel):
    s = relstr(b, base, rel).strip()
    if not s or len(s) > 300 or any(ord(c) < 32 or ord(c) > 126 for c in s):
        return ""
    return s.replace("\\", "/")


def hash32(s):
    return zlib.crc32(s.encode("utf-8")) ^ 0xFFFFFFFF


def dist(a, b):
    return math.sqrt(sum((x - y) ** 2 for x, y in zip(a, b)))


def posstr(p):
    return "(" + ",".join(f"{v:.2f}" for v in p) + ")"


class SqPack:
    def __init__(self, root):
        p = Path(root)
        if p.name.lower() == "ffxiv":
            self.base, self.pack_root = p, p.parent
        elif (p / "ffxiv").is_dir():
            self.pack_root, self.base = p, p / "ffxiv"
        else:
            self.pack_root, self.base = p.parent, p
        self.entries = {}
        self.loaded_cats = set()
        self.cache = {}

    def _index_dirs(self):
        dirs = [self.base]
        if self.pack_root.is_dir():
            dirs += [d for d in self.pack_root.iterdir()
                     if d.is_dir() and d.name.lower().startswith("ex")]
        return dirs

    def _load_category(self, cat):
        if cat in self.loaded_cats:
            return
        self.loaded_cats.add(cat)
        prefix = f"{cat:02x}"
        for d in self._index_dirs():
            for idx in sorted(d.glob(f"{prefix}*.win32.index")):
                self._load_index(idx)

    def _load_index(self, path):
        try:
            with open(path, "rb") as f:
                f.seek(0x408)
                rec = f.read(72)
                if len(rec) < 8:
                    return
                off, size = struct.unpack_from("<II", rec, 0)
                f.seek(off)
                block = f.read(size)
        except OSError:
            return
        for o in range(0, len(block) - 15, 16):
            fh, dh, raw, _ = struct.unpack_from("<IIII", block, o)
            dat_num = (raw & 0xF) // 2
            dat_off = (raw & ~0xF) * 8
            self.entries.setdefault((dh, fh), []).append(
                (path, dat_num, dat_off))

    @staticmethod
    def _read_dat(index_path, dat_num, offset):
        dat = index_path.with_name(index_path.name.replace(
            ".index", f".dat{dat_num}"))
        with open(dat, "rb") as f:
            f.seek(offset)
            hdr = f.read(20)
            if len(hdr) < 20:
                return None
            _size, typ, _total, _, _ = struct.unpack("<IIIII", hdr)
            if typ == 1:
                return b""
            if typ != 2:
                return None
            bc = f.read(4)
            if len(bc) < 4:
                return None
            count = struct.unpack("<I", bc)[0]
            infos = f.read(count * 8)
            out = []
            for i in range(count):
                boff, _bsz, buncomp = struct.unpack_from("<IHH", infos, i * 8)
                f.seek(offset + _size + boff)
                bh = f.read(16)
                if len(bh) < 16:
                    return None
                _s, _unk, comp, uncomp = struct.unpack("<IIII", bh)
                raw = f.read(uncomp if comp == 32000 else comp)
                if comp == 32000:
                    out.append(raw[:uncomp])
                else:
                    out.append(zlib.decompress(raw, -15))
            return b"".join(out)

    def read(self, path):
        path = path.replace("\\", "/").lstrip("/").lower()
        if path in self.cache:
            return self.cache[path]
        catname = path.split("/", 1)[0]
        self._load_category(CATEGORY.get(catname, 0x02))
        slash = path.rfind("/")
        if slash < 0:
            return None
        dh = hash32(path[:slash])
        fh = hash32(path[slash + 1:])
        data = None
        for idx, dat_num, off in self.entries.get((dh, fh), []):
            try:
                data = self._read_dat(idx, dat_num, off)
                if data is not None:
                    break
            except (OSError, struct.error, zlib.error):
                continue
        self.cache[path] = data
        return data


def territory_bg(pack, tid):
    """Return (name, bg_path) from TerritoryType EXD, or (None, None)."""
    exh = pack.read("exd/territorytype.exh")
    if not exh or len(exh) < 32:
        return None, None
    data_off = u16(exh, 6)
    field_count = u16(exh, 8)
    exd_count = u16(exh, 10)
    fields = []
    o = 0x20
    for _ in range(field_count):
        if o + 4 > len(exh):
            break
        fields.append((u16(exh, o), u16(exh, o + 2)))
        o += 4
    defs = []
    for _ in range(exd_count):
        if o + 8 > len(exh):
            break
        defs.append((u32(exh, o), u32(exh, o + 4)))
        o += 8
    for suffix in ("_en", ""):
        for start_id, _count in defs:
            f = pack.read(f"exd/territorytype_{start_id}{suffix}.exd")
            if not f or len(f) < 0x20:
                continue
            index_size = u32(f, 8)
            for i in range(min(index_size // 8, 10000)):
                ro = 0x20 + i * 8
                if ro + 8 > len(f):
                    break
                rid, row = struct.unpack_from("<II", f, ro)
                if rid != tid:
                    continue
                strings = []
                for typ, off in fields:
                    if typ != 0:
                        continue
                    so = row + 6 + off
                    if so + 4 > len(f):
                        continue
                    so_abs = row + 6 + data_off + u32(f, so)
                    s = cstr(f, so_abs)
                    if s:
                        strings.append(s)
                bg = next((s for s in strings if s.lower().startswith("bg/")),
                          None)
                if bg and not bg.lower().endswith(".lgb"):
                    bg += ".lgb"
                name = next((s for s in strings
                             if "gold saucer" in s.lower()), None)
                return name, bg.replace("\\", "/")
    return None, None


def parse_lgb(b):
    if not b or len(b) < 36 or b[:4] != b"LGB1":
        return []
    groups = []
    uid = 0
    gcount = max(0, min(i32(b, 32), 4096))
    for gi in range(gcount):
        goto = 36 + gi * 4
        if goto + 4 > len(b):
            break
        goff = 36 + i32(b, goto)
        if goff < 0 or goff + 52 > len(b):
            continue
        gname = relstr(b, goff, i32(b, goff + 4))
        ebase = goff + i32(b, goff + 8)
        ecount = max(0, min(i32(b, goff + 12), 100000))
        entries = []
        for ei in range(ecount):
            eo = ebase + ei * 4
            if eo + 4 > len(b):
                break
            eoff = ebase + i32(b, eo)
            if eoff < 0 or eoff + 48 > len(b):
                continue
            typ = i32(b, eoff)
            e = {
                "uid": uid,
                "type": typ,
                "id": u32(b, eoff + 4),
                "name": relstr(b, eoff, i32(b, eoff + 8)),
                "pos": (f32(b, eoff + 12), f32(b, eoff + 16),
                        f32(b, eoff + 20)),
                "group": gname,
            }
            uid += 1
            if typ == 1 and eoff + 80 <= len(b):
                e["model"] = pathstr(b, eoff, i32(b, eoff + 48))
                e["visible"] = b[eoff + 72]
            elif typ == 6 and eoff + 92 <= len(b):
                e["path"] = pathstr(b, eoff, i32(b, eoff + 48))
                e["state"] = {
                    "door": i32(b, eoff + 52),
                    "rot": i32(b, eoff + 64),
                    "auto": i8(b, eoff + 68),
                    "loop": i8(b, eoff + 69),
                    "transform": i32(b, eoff + 84),
                    "color": i32(b, eoff + 88),
                    "bound_client": u32(b, eoff + 72),
                    "move": i32(b, eoff + 76),
                }
            elif typ == 45 and eoff + 68 <= len(b):
                e["base_id"] = u32(b, eoff + 48)
                e["bound"] = u32(b, eoff + 52)
                e["linked"] = u32(b, eoff + 56)
            entries.append(e)
        groups.append((u32(b, goff), gname, entries))
    return groups


def parse_sgb(b):
    if not b or len(b) < 20 or b[:4] != b"SGB1":
        return []
    tf = 20 + i32(b, 36)
    if tf < 0 or tf + 8 > len(b):
        return []
    table = tf + i32(b, tf)
    count = max(0, min(i32(b, tf + 4), 100000))
    timelines = []
    for i in range(count):
        to = table + i * 44
        if to < 0 or to + 44 > len(b):
            break
        timelines.append({
            "name": relstr(b, to, i32(b, to + 4)),
            "member_id": u32(b, to),
            "timeline_id": u32(b, to + 28),
            "auto": i8(b, to + 32),
            "loop": i8(b, to + 33),
            "collision": i32(b, to + 36),
            "path": pathstr(b, to, i32(b, to + 16)),
        })
    return timelines


def inspect_sgb(pack, path, sgb_cache, indent="    "):
    if not path:
        print(f"{indent}SGB path=MISSING")
        return
    key = path.lower()
    if key not in sgb_cache:
        data = pack.read(path)
        if data is None and not key.endswith(".sgb"):
            data = pack.read(path + ".sgb")
        sgb_cache[key] = parse_sgb(data) if data else None
    timelines = sgb_cache[key]
    if timelines is None:
        print(f"{indent}SGB path=\"{path}\" unreadable")
        return
    matches = [t for t in timelines if REEL_RE.search(t["name"])]
    print(f"{indent}SGB path=\"{path}\" timelines={len(timelines)} "
          f"reel_matches={len(matches)}")
    full = bool(REEL_PATH_RE.search(path))
    for t in (timelines if full else matches[:20]):
        extra = f' path="{t["path"]}"' if t["path"] else ""
        print(f'{indent}  TL name="{t["name"]}" id={t["timeline_id"]} '
              f'member_id={t["member_id"]} '
              f'state=auto:{t["auto"]},loop:{t["loop"]},'
              f'collision:{t["collision"]}{extra}')
    if not full and not matches and timelines:
        sample = [t["name"] for t in timelines[:5] if t["name"]]
        if sample:
            print(f'{indent}  sample="{", ".join(sample)}"')


def process_lgb(path, groups, pack, sgb_cache):
    all_entries = [e for _, _, entries in groups for e in entries]
    sgs = [e for e in all_entries if e["type"] == 6]
    eobjs = [e for e in all_entries if e["type"] == 45]
    sg_by_id = {e["id"]: e for e in sgs}
    by_link = {}
    for eo in eobjs:
        for k in ("bound", "linked"):
            v = eo.get(k, 0)
            if v:
                by_link.setdefault(v, []).append(eo)
    inst_hits, base_hits = {}, {}
    for e in all_entries:
        inst_hits.setdefault(e["id"], []).append(e)
        if "base_id" in e:
            base_hits.setdefault(e["base_id"], []).append(e)
    for tid, label in ANCHORS.items():
        hits = inst_hits.get(tid) or base_hits.get(tid) or []
        if not hits:
            continue
        for anchor in hits:
            typ = TYPE_NAMES.get(anchor["type"], str(anchor["type"]))
            pathval = anchor.get("model") or anchor.get("path")
            extra = f' path="{pathval}"' if pathval else ""
            if "visible" in anchor:
                extra += f' state=visible:{anchor["visible"]}'
            print(f'ANCHOR {tid} {label} type={typ} id={anchor["id"]} '
                  f'group="{anchor["group"]}" name="{anchor["name"]}" '
                  f'pos={posstr(anchor["pos"])}{extra}')
            sg_set, eo_set = {}, {}
            for sg in sgs:
                d = dist(anchor["pos"], sg["pos"])
                if d <= RADIUS:
                    sg_set[sg["uid"]] = (d, sg)
            for eo in eobjs:
                d = dist(anchor["pos"], eo["pos"])
                if d <= RADIUS:
                    eo_set[eo["uid"]] = (d, eo)
            if anchor["type"] == 6:
                sg_set.setdefault(anchor["uid"], (0.0, anchor))
            if anchor["type"] == 45:
                eo_set.setdefault(anchor["uid"], (0.0, anchor))
            for _, eo in list(eo_set.values()):
                for k in ("bound", "linked"):
                    sg = sg_by_id.get(eo.get(k, 0))
                    if sg:
                        sg_set.setdefault(sg["uid"], (
                            dist(anchor["pos"], sg["pos"]), sg))
            for _, sg in list(sg_set.values()):
                for eo in by_link.get(sg["id"], []):
                    d = dist(anchor["pos"], eo["pos"])
                    if d <= RADIUS * 2:
                        eo_set.setdefault(eo["uid"], (d, eo))
            if not sg_set and not eo_set:
                print(f"  NEAR none radius={RADIUS:.0f}")
                continue
            for d, sg in sorted(sg_set.values(), key=lambda x: x[0])[:MAX_NEAR]:
                st = sg["state"]
                state = ",".join(f"{k}:{v}" for k, v in st.items())
                print(f'  SG id={sg["id"]} d={d:.1f} group="{sg["group"]}" '
                      f'pos={posstr(sg["pos"])} path="{sg["path"]}" '
                      f'state={state}')
                inspect_sgb(pack, sg["path"], sgb_cache)
            for d, eo in sorted(eo_set.values(), key=lambda x: x[0])[:MAX_NEAR]:
                link = eo.get("bound", 0) in sg_by_id or \
                    eo.get("linked", 0) in sg_by_id
                print(f'  EOBJ id={eo["id"]} d={d:.1f} '
                      f'group="{eo["group"]}" name="{eo["name"]}" '
                      f'pos={posstr(eo["pos"])} '
                      f'state=base:{eo.get("base_id", 0)},'
                      f'bound:{eo.get("bound", 0)},'
                      f'linked:{eo.get("linked", 0)} '
                      f'links_sg:{int(link)}')


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else DEFAULT_ROOT
    pack = SqPack(root)
    name, bg = territory_bg(pack, TERRITORY_ID)
    if bg:
        print(f'TERRITORY {TERRITORY_ID} name="{name or ""}" bg="{bg}"')
    else:
        print(f"TERRITORY {TERRITORY_ID} exd=unresolved")
        print("HINT unresolved: try jumbo_scan.py for a deeper pack scan")
    paths = ([bg] if bg else []) + KNOWN_BG
    seen, done, found = set(), set(), set()
    sgb_cache = {}
    for p in paths:
        key = p.lower()
        if key in seen:
            continue
        seen.add(key)
        data = pack.read(p)
        if not data:
            continue
        groups = parse_lgb(data)
        all_entries = [e for _, _, entries in groups for e in entries]
        inst_ids = {e["id"] for e in all_entries}
        base_ids = {e.get("base_id") for e in all_entries if "base_id" in e}
        hits = [tid for tid in ANCHORS if tid in inst_ids or tid in base_ids]
        if not hits:
            continue
        print(f'LGB path="{p}" groups={len(groups)} entries={len(all_entries)}')
        process_lgb(p, groups, pack, sgb_cache)
        done.add(key)
        found.update(hits)
        if found >= set(ANCHORS):
            break
    for tid, label in ANCHORS.items():
        if tid not in found:
            print(f'ANCHOR {tid} {label} NOT_FOUND')
    if not done and not found:
        print("LGB no candidate contained the anchor ids")
        print("HINT unresolved: try jumbo_scan.py for a deeper pack scan")


if __name__ == "__main__":
    main()
