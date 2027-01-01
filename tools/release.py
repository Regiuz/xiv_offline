"""Build signed Windows distribution files without copying the developer installation."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
BIN = Path("server/Sapphire/bin")
SERVER = ROOT / "build/release-server/bin"
UI = ROOT / "build/release-ui"
PS = ("powershell.exe", "-NoProfile", "-NonInteractive", "-ExecutionPolicy", "RemoteSigned")
VERSION = ROOT / "VERSION"


def parse(value):
    if not re.fullmatch(r"(?:0|[1-9]\d{0,4})(?:\.(?:0|[1-9]\d{0,4})){2}", value, re.ASCII):
        raise ValueError("Expected major.minor.patch, e.g. 0.1.1")
    parts = tuple(map(int, value.split(".")))
    if max(parts) > 65535:
        raise ValueError("Windows version components must be <= 65535")
    return parts


def run(*args, cwd=ROOT):
    subprocess.run(args, cwd=cwd, check=True)


def compiler():
    if found := shutil.which("ISCC.exe"):
        return Path(found)
    for base in ("LOCALAPPDATA", "ProgramFiles(x86)", "ProgramFiles"):
        path = Path(os.environ[base])
        if base == "LOCALAPPDATA":
            path /= "Programs"
        for version in (6, 7):
            exe = path / f"Inno Setup {version}/ISCC.exe"
            if exe.exists():
                return exe
    raise FileNotFoundError("Install Inno Setup 6.7+ or put ISCC.exe on PATH")


def stage(folder):
    def take(source, relative):
        dst = folder / relative
        dst.parent.mkdir(parents=True, exist_ok=True)
        if source.is_symlink() or not source.is_file():
            raise ValueError(f"Missing regular release file {source}")
        shutil.copyfile(source, dst)

    for name in ("VERSION", "navigation.version"):
        take(ROOT / name, name)
    take(UI / "XIV_OFFLINE.exe", "XIV_OFFLINE.exe")
    take(UI / "launcher/XIV_worker.exe", "launcher/XIV_worker.exe")
    take(ROOT / "installer/Restore.cmd", "Restore.cmd")
    for name in ("index.rml style.rcss ishgard.png patch33.jpg jobs.ttf NotoSans-Regular.ttf NotoSerif-Regular.ttf Noto-LICENSE.txt mooglenyan.ico patches.json "
                 "session.ps1 navigation.ps1 patch.ps1 download.ps1 console.ps1 maintenance.ps1 "
                 "updates.ps1 changelog.txt release-public.xml repository.txt").split():
        take(ROOT / "launcher" / name, Path("launcher") / name)
    for name in ("api.exe lobby.exe server.exe dbm.exe libmariadb.dll tools/nav_export.exe "
                 "tools/libmariadb.dll").split():
        take(SERVER / name, BIN / name)
    for plugin in "action common instances mechanics opening quest statuseffect territory".split():
        name = f"compiledscripts/script_{plugin}.dll"
        take(SERVER / name, BIN / name)
    for name, extensions in {"config": [".default"], "sql": [".sql"], "data": [".json"],
                             "web": [".html", ".xml", ".png", ".css", ".js"]}.items():
        source = ROOT / "server/Sapphire" / name
        for path in source.rglob("*"):
            if path.suffix in extensions and path.is_file():
                # Package CMake's runtime snapshot, even if an editor changed a source
                # file during compilation. Exclude stale files removed from the tree.
                relative = Path(name) / path.relative_to(source)
                take(SERVER / relative, BIN / relative)
    maria = Path("runtime/mariadb")
    for name in ("COPYING CREDITS THIRDPARTY bin/mariadb.exe bin/mariadbd.exe "
                 "bin/mariadb-install-db.exe bin/mysqld.exe bin/mariadb-dump.exe").split():
        take(ROOT / maria / name, maria / name)
    for pattern in ("bin/*.dll", "share/**/*.sys", "share/**/*.sql", "share/**/*.xml", "lib/plugin/*.dll"):
        for path in (ROOT / maria).glob(pattern):
            take(path, path.relative_to(ROOT))
    # App-local Visual C++ runtimes, including the exporter in its own directory.
    for pattern in ("msvcp140*.dll", "vcruntime140*.dll", "concrt140.dll"):
        for path in (ROOT / maria / "bin").glob(pattern):
            for target in (Path("."), BIN, BIN / "tools"):
                take(path, target / path.name)
    for name, license_path in {"Sapphire.md": "server/Sapphire/LICENSE.md",
                               "RmlUi.txt": "deps/RmlUi/LICENSE.txt",
                               "FreeType.txt": "deps/freetype/docs/FTL.TXT",
                               "zlib.txt": "server/Sapphire/deps/zlib/LICENSE"}.items():
        take(ROOT / license_path, "licenses/" + name)
    files = sorted(p.relative_to(folder).as_posix() for p in folder.rglob("*") if p.is_file())
    (folder / "package.txt").write_text("\n".join(files + ["package.txt"]) + "\n", encoding="utf-8")


def smoke(folder, client, navigation):
    # Smoke creates accounts, credentials and logs. They must never enter the package.
    with tempfile.TemporaryDirectory(dir=ROOT / "build", prefix="release-smoke-") as temp:
        sandbox = Path(temp)
        shutil.copytree(folder, sandbox, dirs_exist_ok=True)
        # Dungeon and companion tests need real geometry. The clean payload stays cache-free.
        shutil.copytree(navigation, sandbox / BIN / "navi")
        (sandbox / "tests").mkdir()
        shutil.copyfile(ROOT / "tests/smoke.ps1", sandbox / "tests/smoke.ps1")
        shutil.copyfile(SERVER / "xiv_offline_tests.exe", sandbox / BIN / "xiv_offline_tests.exe")
        (sandbox / "local").mkdir()
        (sandbox / "local/settings.txt").write_text(f"client={client}\n", encoding="utf-8")
        try:
            run(*PS, "-File", "launcher/session.ps1", "-Smoke", cwd=sandbox)
        except subprocess.CalledProcessError:
            for name in ("session.log", "xiv_offline_tests.out", "xiv_offline_tests.err", "database.log",
                         "mariadb-install-db.err", "dbm.err", "server.err"):
                path = sandbox / "local" / name
                if path.exists():
                    shutil.copyfile(path, ROOT / "build" / ("release-" + name))
            report = sandbox / BIN / "log/battle-simulation.csv"
            if report.is_file():
                shutil.copyfile(report, ROOT / "build/release-battle-simulation.csv")
            raise


def package(folder, output, version):
    nav = (ROOT / "navigation.version").read_text().strip()
    if not re.fullmatch("[0-9]+", nav):
        raise ValueError("Invalid navigation.version")
    repository = (folder / "launcher/repository.txt").read_text().strip()
    if not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9-]*/[a-zA-Z0-9_][a-zA-Z0-9_.-]*", repository):
        raise ValueError("Invalid launcher/repository.txt")
    run(compiler(), "/Q", f"/DRepository={repository}", f"/DReleaseVersion={version}", f"/DNavigationVersion={nav}",
        f"/DStage={folder}", f"/O{output}", ROOT / "installer/XIVOffline.iss")
    # Existing launchers require this exact installer name in the signed manifest.
    setup = output / f"XIV_Offline_Setup_{version}.exe"
    archive = output / f"XIVHW_Offline_Portable_{version}.zip"
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
        for path in sorted(folder.rglob("*")):
            if path.is_file():
                z.write(path, path.relative_to(folder))
    hashes = "".join(f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}\n" for p in (setup, archive))
    (output / "checksums.sha256").write_text(hashes, encoding="ascii", newline="\n")
    run(*PS, "-File", "tools/sign-release.ps1", "-Directory", output)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("version", nargs="?", help="New version or current VERSION")
    parser.add_argument("--client", default=r"F:\client3.3")
    parser.add_argument("--navigation", type=Path, default=ROOT / BIN / "navi")
    args = parser.parse_args()
    current = VERSION.read_text().strip()
    version = args.version or current
    if parse(version) < parse(current):
        parser.error("Cannot reduce VERSION")
    output = ROOT / "dist" / f"v{version}"
    if output.exists():
        parser.error(f"{output} already exists. Choose a new version or move the previous artifacts.")
    compiler()
    if not any(args.navigation.glob("*/*.navmesh_cache")):
        parser.error("Build navigation first or pass --navigation PATH for the smoke tests")
    if version != current:
        VERSION.write_text(version + "\n", encoding="ascii")
    run(ROOT / "build.cmd", "--release")
    finish_release(version, args.client, args.navigation)


def finish_release(version, client, navigation):
    output = ROOT / "dist" / f"v{version}"
    if output.exists() or VERSION.read_text().strip() != version:
        raise ValueError("Version changed or output directory already exists")
    run(*PS, "-File", "tests/release.ps1")
    output.parent.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ROOT / "build", prefix="distribution-") as temp:
        payload = Path(temp) / "app"
        artifacts = Path(temp) / "artifacts"
        artifacts.mkdir()
        stage(payload)
        smoke(payload, client, navigation)
        package(payload, artifacts, version)
        run(*PS, "-File", "tests/installer.ps1", "-Directory", artifacts, "-Version", version)
        artifacts.rename(output)
    print(f"Ready for GitHub tag v{version}. Upload all four files in {output}.")


if __name__ == "__main__":
    main()
