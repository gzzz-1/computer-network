"""Optional Windows loopback capture of only the endpoints used by loopback.py."""
import ctypes as c
from pathlib import Path
import os
import struct
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[2]
FOLDER = ROOT / "captures" / time.strftime("test-%Y%m%d-%H%M%S")
FILTER = (b"udp and src host 127.0.0.1 and dst host 127.0.0.1 and "
          b"((src port 15060 and dst port 15062) or (src port 15062 and dst port 15060) or "
          b"(src portrange 24000-24033 and dst portrange 24100-24133) or "
          b"(src portrange 24100-24133 and dst portrange 24000-24033))")


class Filter(c.Structure):
    _fields_ = [("length", c.c_uint), ("insns", c.c_void_p)]


class Header(c.Structure):
    _fields_ = [(key, c.c_uint32) for key in ("sec", "usec", "caplen", "size")]


def main():
    system = Path(os.environ["SystemRoot"]) / "System32"
    dll = system / "Npcap" / "wpcap.dll"
    if not dll.exists():
        dll = system / "wpcap.dll"
    if hasattr(os, "add_dll_directory"):
        library_dir = os.add_dll_directory(str(dll.parent))
    pcap = c.CDLL(str(dll))
    pcap.pcap_open_live.restype = c.c_void_p
    pcap.pcap_geterr.restype = c.c_char_p
    error = c.create_string_buffer(512)
    handle = c.c_void_p(pcap.pcap_open_live(b"\\Device\\NPF_Loopback", 65535, 0, 20, error))
    if not handle:
        raise RuntimeError("Npcap loopback unavailable: %r" % error.value)
    try:
        program = Filter()
        if pcap.pcap_compile(handle, c.byref(program), FILTER, 1, -1) != 0:
            raise RuntimeError(pcap.pcap_geterr(handle))
        try:
            if pcap.pcap_setfilter(handle, c.byref(program)) != 0:
                raise RuntimeError(pcap.pcap_geterr(handle))
        finally:
            pcap.pcap_freecode(c.byref(program))
        if pcap.pcap_setnonblock(handle, 1, error) != 0:
            raise RuntimeError(error.value)
        FOLDER.mkdir(parents=True)
        path = FOLDER / "loopback.pcap"
        with path.open("xb") as out:
            out.write(struct.pack("<IHHIIII", 0xa1b2c3d4, 2, 4, 0, 0, 65535, pcap.pcap_datalink(handle)))
            head = c.POINTER(Header)()
            buf = c.c_void_p()
            count = 0
            with subprocess.Popen([sys.executable, str(Path(__file__).with_name("loopback.py")),
                                   "--output", str(FOLDER)]) as test:
                while True:
                    rc = pcap.pcap_next_ex(handle, c.byref(head), c.byref(buf))
                    if rc < 0:
                        raise RuntimeError(pcap.pcap_geterr(handle))
                    if rc == 0:
                        if test.poll() is not None:
                            break
                        time.sleep(.004)
                        continue
                    out.write(bytes(head.contents))
                    out.write(c.string_at(buf, head.contents.caplen))
                    count += 1
            print("Captured", count, "frames in", path)
            if not count or test.returncode:
                raise RuntimeError("empty capture or test failure")
    finally:
        pcap.pcap_close(handle)


if __name__ == "__main__":
    main()
