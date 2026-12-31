import struct
import unittest

import palace_client_data as p


def exd(records):
    return p.page_with(b"EXDF" + bytes(28), records)


def row(fixed, values, fill=0):
    return p.strings(bytes([fill]) * fixed, fixed, [v.encode() for v in values])


def label(rid, column):
    return f"label{rid}:{column}"


ADDONS = (10407, 10408, 10409, 10416, *range(10418, 10427), *range(10428, 10437))
SECTIONS = (
    ("addon", "addon", 0, 4, 4, (0,), ADDONS, (10406, 10410), ()),
    ("deepdungeonitem", "deepdungeonitem", 0, 16, 32, (2, 3),
     tuple(range(1, 14)), (15,), (14,)),
    ("deepdungeonequipment", "deepdungeonequipment", 0, 12, 28, (2, 3),
     (1, 2), (3,), ()),
    ("logmessage", "logmessage", 0, 12, 12, (0,),
     (7246, 7247, 7248, 7249, 7255, 7256), (7245,), ()),
    ("eobj", "eobjname", 2000000, 28, 16, (0, 1),
     (2007187, 2007188), (2007186,), ()),
)


class Reader(dict):
    def read(self, name):
        return self[name]


def fixture():
    src, lab = {}, {}
    duty = exd({1: row(12, ("Duty Name", "Duty Description"))})
    src["instancecontent.exh"] = lab["instancecontent.exh"] = b"\0" * 6 + struct.pack(">H", 12)
    src["instancecontent_0_en.exd"] = lab["instancecontent_0_en.exd"] = duty
    for old, new, page, fixed, other, cols, ids, extra_src, extra_lab in SECTIONS:
        src[old + ".exh"] = b"\0" * 6 + struct.pack(">H", fixed)
        lab[new + ".exh"] = b"\0" * 6 + struct.pack(">H", other)
        src_rows = {rid: row(fixed, [f"s{rid}:{i}" for i in range(len(cols))], (rid * 37) & 255)
                    for rid in (*ids, *extra_src)}
        lab_rows = {rid: row(other, [label(rid, i) for i in range(other // 4)])
                    for rid in (*ids, *extra_lab)}
        src[f"{old}_{page}_en.exd"] = exd(src_rows)
        lab[f"{new}_{page}_en.exd"] = exd(lab_rows)
    return Reader(src), Reader(lab)


class ChangesTest(unittest.TestCase):
    def test_imports_only_localized_names_and_preserves_everything_else(self):
        src, lab = fixture()
        result = dict(p.changes(src, lab))
        expected_pages = [f"{old}_{page}_en.exd"
                          for old, _, page, *_ in SECTIONS]
        self.assertEqual(list(result), expected_pages)
        for old, _, page, fixed, _, cols, ids, extra_src, _ in SECTIONS:
            name = old + f"_{page}_en.exd"
            out = p.rows(result[name])
            before = p.rows(src[name])
            self.assertEqual(set(out), set(before))
            for rid in ids:
                imported = out[rid]
                self.assertEqual(imported[4 * len(cols):fixed], before[rid][4 * len(cols):fixed])
                for i, column in enumerate(cols):
                    self.assertEqual(p.field(imported, fixed, i),
                                     label(rid, column).encode())
            for rid in extra_src:
                self.assertEqual(out[rid], before[rid])
        self.assertNotIn(14, p.rows(result["deepdungeonitem_0_en.exd"]))

    def test_rejects_malformed_schemas(self):
        src, lab = fixture()
        src["deepdungeonitem.exh"] = b"\0" * 6 + struct.pack(">H", 15)
        with self.assertRaisesRegex(ValueError, "Wrong schema for deepdungeonitem"):
            list(p.changes(src, lab))
        src, lab = fixture()
        lab["deepdungeonequipment.exh"] = b"\0" * 6 + struct.pack(">H", 27)
        with self.assertRaisesRegex(ValueError, "Wrong schema for deepdungeonequipment"):
            list(p.changes(src, lab))


if __name__ == "__main__":
    unittest.main()
