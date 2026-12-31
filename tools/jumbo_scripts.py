#!/usr/bin/env python3
"""Read-only scan of SqPack categories 11 then 10 for Gold Saucer identifiers."""
import re
import sys
from jumbo_layout import DEFAULT_ROOT, SqPack

KEY = re.compile(rb"gsc[ _-]?lottery|gold[ _-]?saucer|cactpot|jumbo|lottery", re.I)
EXTRA = re.compile(rb"timeline|director|eobj|animation", re.I)
WORD = re.compile(rb"[A-Za-z_][A-Za-z0-9_./:-]*")


def names(data):
    found = set()
    for segment in data.split(b"\0"):
        for match in WORD.finditer(segment):
            token = match.group(0)
            if b"TEXT_" in token.upper():
                continue
            if KEY.search(token) or EXTRA.search(token):
                found.add(token.decode("ascii", "replace"))
    return found


def main():
    pack = SqPack(sys.argv[1] if len(sys.argv) > 1 else DEFAULT_ROOT)
    for cat in (11, 10):
        pack._load_category(cat)
    for (dh, fh), locs in pack.entries.items():
        data = next((d for loc in locs if (d := pack._read_dat(*loc))), None)
        if not data or not KEY.search(data):
            continue
        found = names(data)
        if found:
            print(f"{dh:08x}:{fh:08x} " + ", ".join(sorted(found)[:16]))


if __name__ == "__main__":
    main()
