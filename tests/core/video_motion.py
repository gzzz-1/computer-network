"""Verify camera-format selection, moving decoded frames and keyframe recovery."""
from pathlib import Path
import subprocess
import time

ROOT = Path(__file__).resolve().parents[2]
EXE = ROOT / "build-win/bin/video-motion-test.exe"
OUT = ROOT / "out/video-motion"
HD, VGA = (1280, 720), (640, 480)


def check(path, own, peer, drop):
    rows = [tuple(map(int, line.split()[1:]))
            for line in path.read_text(encoding="utf8", errors="replace").splitlines()
            if line.startswith("FRAME ")]
    if len(rows) < 8:
        raise RuntimeError(f"Not enough samples in {path}")
    row = rows[-1]
    bps = 2500000 if own == HD else 1200000
    if row[:3] != (*own, bps) or row[3:5] != own or row[6:8] != peer:
        raise RuntimeError(f"Unexpected encoder or frame sizes: {path} {row}")
    if row[10] != (3 if drop else 0):
        raise RuntimeError(f"Unexpected loss: {path} {row}")
    if any(row[i] - rows[-3][i] < 20 for i in (5, 8)):
        raise RuntimeError(f"Motion stopped: {path} {rows[-3:]}")
    if row[9] < bps // 2:  # At least four seconds of payload at the target rate.
        raise RuntimeError(f"Insufficient video payload: {path} {row}")
    print("PASS", path.stem, "send", own, "target", bps, "receive", peer,
          "recent changes", row[8] - rows[-3][8], "lost", row[10], flush=True)


def run(name, second, drop=False):
    clients = []
    try:
        for side, own, peer in [("B", second, HD), ("A", HD, second)]:
            path = OUT / f"{name}-{side}.log"
            with path.open("wb") as log:
                proc = subprocess.Popen([str(EXE), side, str(own[0]), "drop" if drop else "normal"],
                                        stdout=log, stderr=subprocess.STDOUT)
            clients.append((proc, path, own, peer))
            end = time.monotonic() + 10
            while b"READY" not in path.read_bytes():
                if proc.poll() is not None or time.monotonic() > end:
                    raise RuntimeError(f"Startup failed: {path}")
                time.sleep(.05)
        for proc, path, own, peer in clients:
            if proc.wait(timeout=30):
                raise RuntimeError(f"Call failed: {path}")
            check(path, own, peer, drop)
    finally:
        for proc, *_ in clients:
            if proc.poll() is None:
                proc.kill()
                proc.wait()


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    run("hd", HD)
    run("mixed", VGA)
    run("recovery", HD, True)
