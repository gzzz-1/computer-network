"""Fetch the pinned UCRT Qt SDK locally, without changing the system environment."""
from concurrent.futures import ThreadPoolExecutor
import argparse
import hashlib
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / ".deps" / "qt-pkgs"
SDK = ROOT / ".deps" / "qt"
LIST = Path(__file__).with_name("qt-packages.sha256")


def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as f:
        for data in iter(lambda: f.read(1024 * 1024), b""):
            h.update(data)
    return h.hexdigest()


def install(offline=False):
    CACHE.mkdir(parents=True, exist_ok=True)
    SDK.mkdir(exist_ok=True)
    entries = [s.split() for s in LIST.read_text("ascii").splitlines() if s.strip()]
    stamp = SDK / "manifest.sha256"
    version = digest(LIST)
    if (stamp.is_file() and stamp.read_text().strip() == version
            and (SDK / "ucrt64/bin/Qt6Widgets.dll").is_file()):
        print("Qt SDK ready:", SDK)
        return

    def fetch(entry):
        sha, name = entry
        path = CACHE / name
        if path.exists() and digest(path) == sha:
            return path
        if offline:
            raise RuntimeError("Missing or invalid cached file: " + name)
        part = path.with_suffix(".part")
        for host in ("repo.msys2.org", "mirrors.ustc.edu.cn/msys2", "mirrors.tuna.tsinghua.edu.cn/msys2"):
            url = "https://" + host + "/mingw/ucrt64/" + name
            result = subprocess.run(["curl.exe", "-fsSL", "--connect-timeout", "12", "--max-time",
                                     "180", url, "-o", str(part)])
            if not result.returncode and digest(part) == sha:
                part.replace(path)
                print("Verified", name, flush=True)
                return path
        raise RuntimeError("Cannot obtain the pinned Qt dependency " + name)

    with ThreadPoolExecutor(max_workers=6) as pool:
        for path in pool.map(fetch, entries):
            subprocess.run(["tar.exe", "-xf", str(path), "-C", str(SDK), "ucrt64"], check=True)
    stamp.write_text(version, encoding="ascii")
    print("Qt SDK ready:", SDK)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--offline", action="store_true")
    install(parser.parse_args().offline)
