"""Use existing local 3.4 Palace labels in a private 3.3 client. Python 3.10+.

Usage: python tools/palace_client_data.py SOURCE LABEL_CLIENT NEW_DIRECTORY
Use --check SOURCE LABEL_CLIENT NEW_DIRECTORY to verify the three sheet archives.
Only the new copy is written. Do not distribute the generated client.
"""
import argparse
import hashlib
from pathlib import Path
import shutil
import struct
import zlib

VERSION = "2016.07.05.0000.0001"
ARCHIVE = Path("game/sqpack/ffxiv/0a0000.win32")
LABEL_VERSION = "D2016.09.10.0000.0000"


def require(ok, message):
    if not ok:
        raise ValueError(message)


def key(path):
    return zlib.crc32(path.encode("ascii")) ^ 0xffffffff


def align(n):
    return (n + 127) & ~127


def digest(data):
    return hashlib.sha1(data, usedforsecurity=False).digest()


def encode_entry(data):
    """SqPack standard binary entry, split at the client's 16,000-byte block limit."""
    blocks = bytearray()
    info = bytearray()
    for start in range(0, len(data), 16000):
        chunk = data[start:start+16000]
        compressed = zlib.compress(chunk, 9)[2:-4]
        block = struct.pack("<4I", 16, 0, len(compressed), len(chunk)) + compressed
        size = align(len(block))
        info += struct.pack("<IHH", len(blocks), size, len(chunk))
        blocks += block.ljust(size, b"\0")
    size = align(24 + len(info))
    units = len(blocks) // 128
    header = struct.pack("<6I", size, 2, len(data), units, units, len(info) // 8)
    return (header + info).ljust(size, b"\0") + blocks


class Sheets:
    def __init__(self, client):
        base = client / ARCHIVE
        self.files = [Path(str(base) + "." + s) for s in ("index", "index2", "dat0")]
        self.index, self.index2, self.data = [bytearray(p.read_bytes()) for p in self.files]
        self.slots = {}
        self.full = {}
        for buf, fmt, table in [(self.index, "<4I", self.slots), (self.index2, "<2I", self.full)]:
            start, size = struct.unpack_from("<II", buf, 0x408)
            require(start == 2048 and digest(buf[start:start+size]) == buf[1040:1060],
                    "Unexpected sheet index or invalid index checksum")
            for off in range(start, start+size, struct.calcsize(fmt)):
                fields = struct.unpack_from(fmt, buf, off)
                table[fields[0] if len(fields) == 2 else fields[:2]] = off + (4 if len(fields) == 2 else 8)
        require(digest(self.data[2048:]) == self.data[1056:1076], "Invalid sheet data checksum")

    def positions(self, name):
        return [(self.index, self.slots[key(name), key("exd")]),
                (self.index2, self.full[key("exd/" + name)])]

    def read(self, name):
        locs = [struct.unpack_from("<I", buf, i)[0] for buf, i in self.positions(name)]
        require(locs[0] == locs[1] and not locs[0] & 15, f"Unsupported entry {name}")
        start = locs[0] * 8
        h, kind, total, _, _, count = struct.unpack_from("<6I", self.data, start)
        require(kind == 2, f"Expected a binary sheet for {name}")
        data = bytearray()
        for i in range(count):
            offset, _, size = struct.unpack_from("<IHH", self.data, start+24+8*i)
            pos = start + h + offset
            header, _, comp, raw = struct.unpack_from("<4I", self.data, pos)
            pos += header
            require(raw == size, f"Bad block size for {name}")
            data += self.data[pos:pos+raw] if comp == 32000 else zlib.decompress(self.data[pos:pos+comp], -15)
        require(len(data) == total, f"Unexpected size of {name}")
        return bytes(data)

    def replace(self, name, data):
        require(len(self.data) % 128 == 0, "Unaligned archive")
        for buf, i in self.positions(name):
            struct.pack_into("<I", buf, i, len(self.data) // 8)
        self.data += encode_entry(data)

    def archives(self):
        for buf in (self.index, self.index2):
            start, size = struct.unpack_from("<II", buf, 0x408)
            buf[1040:1060] = digest(buf[start:start+size])
        struct.pack_into("<I", self.data, 1036, (len(self.data)-2048)//128)
        self.data[1056:1076] = digest(self.data[2048:])
        for path, buf in zip(self.files, (self.index, self.index2, self.data)):
            buf[1984:2004] = digest(buf[1024:1984])
            yield path.name, buf

    def save_new(self, dest):
        for name, buf in self.archives():
            with (dest / ARCHIVE.parent / name).open("xb") as f:
                f.write(buf)


def rows(page):
    require(page[:4] == b"EXDF", "Invalid EXD page")
    size, payload = struct.unpack_from(">II", page, 8)
    require(32 + size + payload == len(page) and size % 8 == 0, "Invalid EXD table")
    result = {}
    for i in range(32, 32+size, 8):
        rid, pos = struct.unpack_from(">II", page, i)
        length, count = struct.unpack_from(">IH", page, pos)
        require(count == 1 and pos+6+length <= len(page) and rid not in result, "Invalid EXD row")
        result[rid] = page[pos+6:pos+6+length]
    return result


def page_with(page, records):
    table, body = bytearray(), bytearray()
    for rid, row in sorted(records.items()):
        table += struct.pack(">II", rid, 32+8*len(records)+len(body))
        body += struct.pack(">IH", len(row), 1) + row
    return page[:8] + struct.pack(">II", len(table), len(body)) + page[16:32] + table + body


def strings(row, fixed, values):
    head = bytearray(row[:fixed])
    text = bytearray()
    for i, value in enumerate(values):
        struct.pack_into(">I", head, 4*i, len(text))
        text += value
        text.append(0)
    return bytes(head + text + bytes(-(fixed + len(text) + 6) % 4))


def field(row, fixed, column):
    offset, = struct.unpack_from(">I", row, 4*column)
    start = fixed + offset
    return row[start:row.index(0, start)]


def changes(source, labels):
    # Map the 3.4 display name and description back to the two 3.3 fields.
    # Never import 3.4 item stats, icons, director rows or new pomanders.
    # Skip newer UI macros referring to columns unavailable in 3.3.
    sections = (
        ("addon", "addon", 0, 4, 4, (0,), [10407, 10408, 10409, 10416,
            *range(10418, 10427), *range(10428, 10437)]),
        ("deepdungeonitem", "deepdungeonitem", 0, 16, 32, (2, 3), range(1, 14)),
        ("deepdungeonequipment", "deepdungeonequipment", 0, 12, 28, (2, 3), (1, 2)),
        ("logmessage", "logmessage", 0, 12, 12, (0,), (7246, 7247, 7248, 7249, 7255, 7256)),
        ("eobj", "eobjname", 2000000, 28, 16, (0, 1), (2007187, 2007188)),
    )
    for old, new, page_id, fixed, other, columns, ids in sections:
        for reader, sheet, size in ((source, old, fixed), (labels, new, other)):
            h = reader.read(sheet + ".exh")
            require(struct.unpack_from(">H", h, 6)[0] == size, "Wrong schema for " + sheet)
        suffix = f"_{page_id}_en.exd"
        page = source.read(old + suffix)
        records = rows(page)
        localized = rows(labels.read(new + suffix))
        for rid in ids:
            values = [field(localized[rid], other, col) for col in columns]
            records[rid] = strings(records[rid], fixed, values)
        yield old + suffix, page_with(page, records)


def validate(source, dest, labels):
    original, built = Sheets(source), Sheets(dest)
    for name, expected in changes(original, labels):
        require(built.read(name) == expected, "Failed round trip for " + name)
        original.replace(name, expected)
    for name in ("instancecontent.exh", "instancecontent_0_en.exd",
                 "addon_0_ja.exd", "addon_0_de.exd", "addon_0_fr.exd"):
        require(original.read(name) == built.read(name), "Unexpected change to " + name)
    for (name, expected), actual in zip(original.archives(), (built.index, built.index2, built.data)):
        require(expected == actual, "Unrelated archive changes in " + name)
    print("Verified local Palace labels, unchanged native duty rows and other languages.")


def build(source, dest, labels):
    require(not dest.exists() and source not in dest.parents, "Choose a new folder outside the client.")
    sheets = Sheets(source)
    for name, data in changes(sheets, labels):
        sheets.replace(name, data)
    game = source / "game"
    target = dest / "game"
    dest.mkdir(parents=True, exist_ok=False)
    target.mkdir()
    for name in ("ffxiv.exe", "ffxiv_dx11.exe", "bink2w32.dll", "bink2w64.dll", "ffxivgame.ver"):
        shutil.copyfile(game / name, target / name)
    # No player settings, saved data, update files or account information.
    for directory in ("sqpack", "movie"):
        folder = game / directory
        if directory == "movie" and not folder.exists():
            continue
        def omit(path, names):
            return [x for x in names if Path(path) / x in sheets.files]
        shutil.copytree(folder, target / directory, ignore=omit)
    sheets.save_new(dest)
    del sheets
    validate(source, dest, labels)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("label_client", type=Path)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    source, dest = args.source.resolve(), args.destination.resolve()
    require((source / "game/ffxivgame.ver").read_text().strip() == VERSION,
            "Expected the supported 3.3 game folder.")
    label_path = args.label_client.resolve()
    require((label_path / "game/ffxivgame.ver").read_text().strip() == LABEL_VERSION,
            "Expected the supported local 3.4 label client.")
    require(label_path not in dest.parents, "Choose a directory outside the label client.")
    (validate if args.check else build)(source, dest, Sheets(label_path))


if __name__ == "__main__":
    main()
