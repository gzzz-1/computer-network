"""Create a relocatable Windows x64 ZIP from the release build."""
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
HERE = ROOT / "packaging"
OUT = ROOT / "out"
GUI = ROOT / "build-win/gui"
DEPS = ROOT / ".deps"
NAME = "BUPT-Talk-1.0.0-Windows-x64"


def checksum(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def include_dlls(folder):
    # Follow the imports of the executable and the two plugins loaded at runtime.
    available = {p.name.lower(): p for p in GUI.glob("*.dll")}
    todo = ["BUPT-Talk.exe", "platforms/qwindows.dll", "sqldrivers/qsqlite.dll"]
    seen = set()
    while todo:
        filename = todo.pop()
        if filename.lower() in seen:
            continue
        seen.add(filename.lower())
        dest = folder / filename
        dest.parent.mkdir(exist_ok=True, parents=True)
        shutil.copy2(GUI / filename, dest)
        report = subprocess.check_output([str(DEPS/"mingw64/bin/objdump.exe"), "-p", filename],
                                          cwd=GUI, text=True, encoding="utf-8", errors="replace")
        for dependency in re.findall(r"DLL Name:\s*(\S+)", report):
            key = dependency.lower()
            if key in available:
                todo.append(available[key].name)
            elif not (key.startswith(("api-ms-", "ext-ms-")) or
                      (Path(os.environ["SystemRoot"])/"System32"/dependency).is_file()):
                raise RuntimeError("Missing dependency: %s -> %s" % (filename, dependency))
    for expected in ("libvpx-1.dll","sdl2.dll","qt6widgets.dll","qt6sql.dll","libstdc++-6.dll"):
        if expected not in seen:
            raise RuntimeError("Incomplete runtime: "+expected)
    if "qt6test.dll" in seen:
        raise RuntimeError("Test dependency in desktop client")
    shutil.copy2(GUI/"qt.conf",folder/"qt.conf")
    return sorted(seen)


def licenses(folder):
    shutil.copytree(HERE/"licenses",folder)
    qt = DEPS/"qt/ucrt64/share"
    shutil.copytree(qt/"licenses",folder/"msys2")
    shutil.copy2(next((qt/"icu").glob("*/LICENSE")),folder/"ICU.txt")
    shutil.copy2(DEPS/"SDL2-2.32.10/LICENSE.txt",folder/"SDL2.txt")
    pj = DEPS/"pjproject-2.18"
    shutil.copy2(pj/"COPYING",folder/"PJPROJECT.txt")
    for name in ("COPYING","LICENSE","COPYRIGHT"):
        for path in (pj/"third_party").rglob(name):
            dest=folder/"pjproject"/path.relative_to(pj/"third_party")
            dest.parent.mkdir(parents=True,exist_ok=True)
            shutil.copy2(path,dest)
    shutil.copy2(ROOT/"scripts/qt-packages.sha256",folder/"qt-packages.sha256")


def package():
    OUT.mkdir(exist_ok=True)
    archive=OUT/(NAME+".zip")
    with tempfile.TemporaryDirectory(dir=OUT) as temp:
        stage = Path(temp)/NAME
        runtime = include_dlls(stage)
        licenses(stage/"licenses")
        (stage/"双窗口自测.cmd").write_bytes((HERE/"demo.cmd").read_text("ascii").replace("\n","\r\n").encode("ascii"))
        (stage/"使用说明.txt").write_bytes((HERE/"使用说明.txt").read_text("utf-8").replace("\n","\r\n").encode("utf-8-sig"))
        rows = [checksum(p)+"  "+p.relative_to(stage).as_posix() for p in sorted(stage.rglob("*")) if p.is_file()]
        (stage/"SHA256SUMS.txt").write_text("\n".join(rows)+"\n", encoding="utf8")
        tmp = Path(temp)/archive.name
        with zipfile.ZipFile(tmp,"w",zipfile.ZIP_DEFLATED,compresslevel=6) as z:
            for p in sorted(stage.rglob("*")):
                if p.is_file():
                    z.write(p, p.relative_to(temp))
        with zipfile.ZipFile(tmp) as z:
            if z.testzip(): raise RuntimeError("Bad archive")
        tmp.replace(archive)
    print("Packaged",len(runtime),"executables / libraries.",archive.name,archive.stat().st_size,checksum(archive))


if __name__=="__main__":
    package()
