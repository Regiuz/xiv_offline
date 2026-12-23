"""Run one scoped Pi coding agent with the project's DeepSeek model."""

import argparse
import ctypes
from ctypes import wintypes
import getpass
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
PI = ROOT / "tools/astra"
HOST = "litellm.ogilvie.pl"
BASE = "/mordred"
MODEL = "deepseek-v4.1-flash-uncensored"
CREDENTIAL = f"XIV_OFFLINE/{HOST}{BASE}"


class WorkerError(Exception):
    pass


class Credential(ctypes.Structure):
    # CREDENTIALW, using a generic credential private to the current Windows user.
    _fields_ = [
        ("Flags", wintypes.DWORD), ("Type", wintypes.DWORD),
        ("TargetName", wintypes.LPWSTR), ("Comment", wintypes.LPWSTR),
        ("LastWritten", wintypes.FILETIME), ("CredentialBlobSize", wintypes.DWORD),
        ("CredentialBlob", ctypes.c_void_p), ("Persist", wintypes.DWORD),
        ("AttributeCount", wintypes.DWORD), ("Attributes", ctypes.c_void_p),
        ("TargetAlias", wintypes.LPWSTR), ("UserName", wintypes.LPWSTR),
    ]


def windows_key(value=None):
    if os.name != "nt":
        raise WorkerError("Set XIV_GLM_API_KEY outside Windows.")
    api = ctypes.WinDLL("Advapi32.dll", use_last_error=True)
    ptr = ctypes.POINTER(Credential)
    generic = 1
    if value is not None:
        blob = value.encode("utf-16-le")
        buf = ctypes.create_string_buffer(blob)
        item = Credential(Type=generic, TargetName=CREDENTIAL, UserName="XIV_OFFLINE",
                          CredentialBlobSize=len(blob), CredentialBlob=ctypes.addressof(buf),
                          Persist=2)  # CRED_PERSIST_LOCAL_MACHINE, no roaming
        api.CredWriteW.argtypes = [ptr, wintypes.DWORD]
        if not api.CredWriteW(ctypes.byref(item), 0):
            raise WorkerError(f"Credential write failed (Windows {ctypes.get_last_error()}).")
        return
    saved = ptr()
    api.CredReadW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, ctypes.POINTER(ptr)]
    if not api.CredReadW(CREDENTIAL, generic, 0, ctypes.byref(saved)):
        raise WorkerError(f"Credential unavailable (Windows {ctypes.get_last_error()}). Run --configure.")
    try:
        item = saved.contents
        return ctypes.string_at(item.CredentialBlob, item.CredentialBlobSize).decode("utf-16-le")
    finally:
        api.CredFree.argtypes = [ctypes.c_void_p]
        api.CredFree.restype = None
        api.CredFree(saved)


def run(key, root, task, reads, writes, check, *, exercise=False):
    if not key or not key.isascii() or not key.isprintable() or key.strip() != key:
        raise WorkerError("Invalid credential format.")
    if not shutil.which("node") or not (PI / "node_modules/@earendil-works/pi-coding-agent").is_dir():
        raise WorkerError("Install Node 22.19+ and run npm.cmd ci --prefix tools/astra --ignore-scripts")
    # Keep the key out of command lines, session files and the check process.
    config = dict(task=task, reads=reads, writes=writes, check=check, key=key, exercise=exercise,
                  endpoint=f"https://{HOST}{BASE}", model=MODEL)
    env = os.environ.copy()
    for name in ("XIV_GLM_API_KEY", "NODE_OPTIONS", "NODE_DEBUG", "OPENAI_LOG"):
        env.pop(name, None)
    result = subprocess.run(["node", str(PI / "worker.mjs")], cwd=root, env=env,
                            input=json.dumps(config).encode("utf-8"))
    if result.returncode:
        raise WorkerError(f"Pi worker failed (exit {result.returncode}). Inspect any partial edits.")


def self_test(key):
    (ROOT / "build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="astra-", dir=ROOT / "build") as directory:
        sample = Path(directory) / "example.mjs"
        sample.write_text("export const answer = 6 * ;\n", encoding="utf-8")
        run(key, directory, "Read example.mjs. Run check and observe the syntax failure. "
            "Replace only the missing operand with 7 using edit, then run check again. "
            "Report both outcomes.", [], [sample.name], ["node", "--check", sample.name], exercise=True)
        if sample.read_text(encoding="utf-8").strip() != "export const answer = 6 * 7;":
            raise WorkerError("Unexpected self-test edit.")
        subprocess.run(["node", "--check", sample.name], cwd=directory, check=True)
        print(f"PASS {MODEL} edited a temporary file and the independent syntax check passed.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--self-test", action="store_true", help="Exercise a live worker in a disposable directory")
    mode.add_argument("--configure", action="store_true", help="Test and save a replacement Windows credential")
    parser.add_argument("--read", action="append", default=[], metavar="PATH", help="Readable file or source tree, repeatable")
    parser.add_argument("--write", action="append", default=[], metavar="FILE", help="Editable file, also readable, repeatable")
    parser.add_argument("--task", help="Task and acceptance criteria (default: standard input)")
    parser.add_argument("--check", nargs=argparse.REMAINDER, help="Fixed executable and arguments, must be last")
    args = parser.parse_args()
    if args.configure:
        if not sys.stdin.isatty():
            raise WorkerError("Run --configure in an interactive terminal.")
        key = getpass.getpass("LiteLLM key (hidden): ")
        self_test(key)
        windows_key(key)
        if windows_key() != key:
            raise WorkerError("Credential readback failed.")
        print(f"Verified {MODEL} and saved {CREDENTIAL}.")
        return
    key = os.environ.get("XIV_GLM_API_KEY") or windows_key()
    if args.self_test:
        self_test(key)
        return
    if not args.read and not args.write:
        parser.error("Provide a --read path or --write file relative to the project root.")
    if args.check == []:
        parser.error("--check needs an executable and arguments.")
    task = (args.task or sys.stdin.read()).strip()
    if not task:
        parser.error("Give a task via --task or stdin.")
    run(key, ROOT, task, args.read, args.write, args.check)


if __name__ == "__main__":
    try:
        main()
    except WorkerError as error:
        sys.exit(str(error))
