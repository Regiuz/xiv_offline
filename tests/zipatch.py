"""Black-box checks for XIV_OFFLINE's private ZiPatch entry point (Python 3.10+)."""
import os
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path


def chunk(kind, data):
    return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))


def sqpk(command):
    return chunk(b'SQPK', struct.pack('>I', 4 + len(command)) + command)


def block(data, stored=False):
    packed = data if stored else zlib.compress(data)[2:-4]
    result = struct.pack('<IIII', 16, 0, 32000 if stored else len(packed), len(data)) + packed
    return result + bytes(-len(result) % 128)


def file_add(name, data, length, offset=0):
    path = name.encode('ascii') + b'\0'
    return sqpk(struct.pack('>4sQQII', b'FA', offset, length, len(path), 0) + path + data)


def archive(cmd, offset, units, tail=0, data=b''):
    return sqpk(struct.pack('>4sIIIII', cmd, 0x020100, 0, offset, units, tail) + data)


def main(exe):
    start = b'\x91ZIPATCH\r\n\x1a\n' + chunk(b'FHDR', b'\0\0\3\0DIFF' + bytes(236))
    end = chunk(b'EOF_', bytes(32))
    with tempfile.TemporaryDirectory() as parent:
        work = Path(parent) / ('.xivoffline-' + '1' * 32)
        stage = work / 'game'
        stage.mkdir(parents=True)
        patch = work / 'input.patch'

        def apply(body, success=False, ending=end, directory=stage):
            patch.write_bytes(start + body + ending)
            p = subprocess.run([exe, '--apply-zipatch', directory, patch], capture_output=True,
                               creationflags=subprocess.CREATE_NO_WINDOW, timeout=15)
            if success:
                assert p.returncode == 0, p.stdout
                progress = list(map(int, p.stdout.splitlines()))
                assert progress == sorted(progress) and progress[-1] == 100
            else:
                assert p.returncode == 1 and b'ZiPatch error:' in p.stdout, (p.returncode, p.stdout)

        name = 'sqpack/ex1/020100.win32.index'
        text = b'abc' * 500
        first = file_add(name, block(text), len(text))
        apply(first + file_add(name, block(b'end', True), 3, len(text)) +
              archive(b'A', 16, 3, 1, b'X'*384) + archive(b'D', 17, 2), success=True)
        assert (stage / name).read_bytes() == text + b'end'
        data = (stage / 'sqpack/ex1/020100.win32.dat0').read_bytes()
        assert data[2048:] == b'X'*128 + struct.pack('<IIII', 128, 0, 0, 1) + bytes(368)
        apply(file_add(name, block(text), len(text)-1))
        apply(file_add(name, block(text)[:-1], len(text)))
        apply(file_add(name, block(text), len(text), 42))
        apply(file_add('../escape', block(text), len(text)))
        assert not (work / 'escape').exists()
        apply(first[:-1] + bytes([first[-1] ^ 1]))
        apply(first, ending=end[:-1])
        apply(first, ending=end + b'trailing')
        apply(first + archive(b'A', 0xffffffff, 1, data=bytes(128)))
        apply(first + sqpk(b'UNKNOWN!'))
        apply(first, directory=work)
        target = work / 'external'
        target.write_bytes(b'preserved')
        os.link(target, stage / 'ffxiv.exe')
        apply(file_add('ffxiv.exe', block(text), len(text)))
        assert target.read_bytes() == b'preserved'
    print('Native ZiPatch checks passed.')


if __name__ == '__main__':
    main(Path(sys.argv[1] if len(sys.argv)>1 else 'XIV_OFFLINE.exe').resolve())
