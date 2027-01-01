#!/usr/bin/env python3
"""Read-only verifier for the XIVHW Offline 3.3 replay (Python 3.10)."""
import fnmatch, hashlib, os, stat, sys

MARKERS = (("ffxivgame.ver", "2016.07.05.0000.0001"),
           ("sqpack/ex1/ex1.ver", "2016.05.21.0000.0001"))
EXTRA = ("ffxiv.exe", "ffxiv_dx11.exe", "bink2w32.dll", "bink2w64.dll",
         "fileinfo.fiin", "movie/ex1/00004.bk2", "movie/ex1/fileinfo.fiin",
         "movie/ffxiv/fileinfo.fiin", *(f"movie/ffxiv/{i:05}.dat" for i in range(4)))
SQDIRS = ("sqpack/ffxiv", "sqpack/ex1")
PATTERNS = ("*.win32.index", "*.win32.index2", "*.dat*")
CHUNK = 4 * 1024 * 1024

def regular(path):
    try:
        return stat.S_ISREG(os.lstat(path).st_mode)
    except OSError:
        return False

def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(CHUNK), b""):
            h.update(block)
    return h.hexdigest()

def list_files(root, sub):
    d = os.path.join(root, sub)
    if os.path.islink(d) or not os.path.isdir(d):
        return None
    out = {}
    with os.scandir(d) as it:
        for e in it:
            if regular(e.path) and any(fnmatch.fnmatchcase(e.name, p) for p in PATTERNS):
                out[e.name] = os.lstat(e.path).st_size
    return out

def main():
    args = sys.argv[1:]
    quick = "--quick" in args
    args = [a for a in args if a != "--quick"]
    if len(args) != 2:
        print("usage: verify_patch_route.py [--quick] UPGRADED REFERENCE", file=sys.stderr)
        return 2
    up, ref = args
    diffs = []
    def diff(msg):
        diffs.append(msg)
        print(msg)
    for root in (up, ref):
        for folder in ("", "sqpack", *SQDIRS, "movie", "movie/ffxiv", "movie/ex1"):
            path = os.path.join(root, folder)
            if os.path.islink(path) or (os.path.exists(path) and
                    getattr(os.lstat(path), "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT):
                print("Refusing redirected directory", path)
                return 1
    for rel, want in MARKERS:
        p = os.path.join(up, rel)
        if not regular(p):
            diff("marker missing/not regular: upgraded/" + rel)
            continue
        with open(p, "rb") as f:
            got = f.read(21).decode("ascii", "replace")
        if got != want:
            diff("marker upgraded/%s: %r != %r" % (rel, got, want))
    for sub in SQDIRS:
        u, r = list_files(up, sub), list_files(ref, sub)
        if u is None:
            diff("missing upgraded directory: " + sub)
        if r is None:
            diff("missing reference directory: " + sub)
        if u is None or r is None:
            continue
        if not r:
            diff("empty reference directory: " + sub)
        for n in sorted(set(u) - set(r)):
            diff("extra in upgraded %s/%s (%d bytes)" % (sub, n, u[n]))
        for n in sorted(set(r) - set(u)):
            diff("missing in upgraded %s/%s (%d bytes)" % (sub, n, r[n]))
        for n in sorted(set(u) & set(r)):
            if u[n] != r[n]:
                diff("size %s/%s: upgraded %d != reference %d" % (sub, n, u[n], r[n]))
            if quick and fnmatch.fnmatchcase(n, "*.dat*"):
                continue
            hu = sha256(os.path.join(up, sub, n))
            hr = sha256(os.path.join(ref, sub, n))
            if hu != hr:
                diff("sha256 %s/%s: upgraded %s != reference %s" % (sub, n, hu, hr))
    for rel in EXTRA:
        upath, rpath = os.path.join(up, rel), os.path.join(ref, rel)
        uok, rok = regular(upath), regular(rpath)
        if not uok:
            diff("missing upgraded: " + rel)
        if not rok:
            diff("missing reference: " + rel)
        if not (uok and rok):
            continue
        us, rs = os.lstat(upath).st_size, os.lstat(rpath).st_size
        if us != rs:
            diff("size %s: upgraded %d != reference %d" % (rel, us, rs))
        if quick and rel.endswith((".dat", ".bk2")):
            continue
        hu, hr = sha256(upath), sha256(rpath)
        if hu != hr:
            diff("sha256 %s: upgraded %s != reference %s" % (rel, hu, hr))
    if diffs:
        print("FAIL: %d difference(s)" % len(diffs))
        return 1
    print("OK: replay result matches expectations")
    return 0
if __name__ == "__main__":
    sys.exit(main())
