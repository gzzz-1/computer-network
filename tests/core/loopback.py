"""Run two real PJSIP endpoints. No microphone, webcam or external destination."""
from contextlib import ExitStack
from pathlib import Path
import argparse
import re
import subprocess
import threading
import time

HERE = Path(__file__).resolve().parent
PORTABLE = (HERE / "bupt-call.exe").is_file()
ROOT = HERE if PORTABLE else HERE.parent.parent
DEFAULT_EXE = HERE / "bupt-call.exe" if PORTABLE else ROOT / "build-win/bin/bupt-call.exe"


class Client:
    def __init__(self, exe, sip, rtp, folder):
        self.log = folder / ("endpoint-%s.log" % sip)
        self.lines = []
        self.uri = "sip:127.0.0.1:%s" % sip
        self.proc = subprocess.Popen([str(exe.resolve()), "--test-media", "--panel", "--port", str(sip),
                                      "--rtp", str(rtp), "--timeout", "5" if sip == 15060 else "9"],
                                     stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                     stderr=subprocess.STDOUT)
        self.reader = threading.Thread(target=self.read, daemon=True)
        self.reader.start()

    def read(self):
        with self.log.open("w", encoding="utf-8") as output:
            for raw in self.proc.stdout:
                line = raw.decode("utf-8", "replace").strip()
                print(line, file=output, flush=True)
                self.lines.append(line)

    def send(self, command):
        self.proc.stdin.write((command + "\n").encode("ascii"))
        self.proc.stdin.flush()

    def wait(self, pattern, mark, timeout=12):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            for line in self.lines[mark:]:
                if line.startswith(("FATAL", "ERROR")):
                    raise RuntimeError(self.uri + " " + line)
                if re.search(pattern, line):
                    return line
            if self.proc.poll() is not None:
                break
            time.sleep(.03)
        raise RuntimeError("missing %s on %s, exit=%s\n%s" %
                           (pattern, self.uri, self.proc.poll(), "\n".join(self.lines[-8:])))

    def close(self):
        try:
            if self.proc.poll() is None:
                self.send("quit")
                self.proc.wait(timeout=8)
        except (BrokenPipeError, subprocess.TimeoutExpired):
            self.proc.kill()
            self.proc.wait()
        self.reader.join(2)


def scenario(a, b, action):
    ma, mb = len(a.lines), len(b.lines)
    mode = "video" if action == "video" else "voice"
    a.send(mode + " " + b.uri)
    b.wait("STATE Incoming .*in " + mode, mb)
    a.wait("STATE Ringing ", ma)
    if action == "reject":
        b.send("reject")
        a.wait("SIP .* RX SIP/2.0 486", ma)
    elif action == "cancel":
        a.send("cancel")
        b.wait("SIP .* RX CANCEL ", mb)
        a.wait("SIP .* RX SIP/2.0 487", ma)
    elif action == "timeout":
        a.wait("STATE Ended .*reason=timeout", ma)
    else:
        b.send("answer")
        for client, mark in [(a, ma), (b, mb)]:
            client.wait("STATE Connected ", mark)
            client.wait(r"RTP audio .* tx=[1-9]\d* rx=[1-9]", mark)
            if mode == "video":
                client.wait(r"RTP video .* tx=[1-9]\d* rx=[1-9]", mark)
        if mode == "video":
            stop = len(a.lines)
            a.send("camera-off")
            a.wait("STATE Connected .*camera=0", stop)
            restart = len(a.lines)
            a.send("camera-on")
            a.wait("STATE Connected .*camera=1", restart)
            before = next(s for s in reversed(a.lines[:stop]) if s.startswith("RTP video"))
            previous = int(re.search(r"tx=(\d+)", before).group(1))
            after = a.wait(r"RTP video .* tx=[1-9]\d* rx=[1-9]", restart)
            if int(re.search(r"tx=(\d+)", after).group(1)) <= previous:
                raise RuntimeError("no new video packets after restarting capture")
        else:
            a.send("mute")
            a.wait("STATE Connected .*muted=1", ma)
            unmute = len(a.lines)
            a.send("unmute")
            a.wait("STATE Connected .*muted=0", unmute)
        b.send("hangup")
        a.wait("SIP .* RX BYE ", ma)
    for client, mark in [(a, ma), (b, mb)]:
        client.wait("STATE Ended ", mark)
        client.wait("STATE Idle ", mark)
        client.wait(r"SIP .* ACK ", mark)
    print("PASS", action, a.uri, "->", b.uri, flush=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--exe", type=Path, default=DEFAULT_EXE)
    parser.add_argument("--output", type=Path, default=ROOT / "captures/loopback")
    args = parser.parse_args()
    args.output.mkdir(exist_ok=True, parents=True)
    with ExitStack() as stack:
        a = Client(args.exe, 15060, 24000, args.output)
        stack.callback(a.close)
        b = Client(args.exe, 15062, 24100, args.output)
        stack.callback(b.close)
        for client in (a, b):
            client.wait("STATE Idle", 0)
        for action in ["voice", "reject", "cancel", "video", "timeout", "video", "voice"]:
            scenario(a, b, action)
            if action != "timeout":
                a, b = b, a
    for client in (a, b):
        if client.proc.returncode or any(s.startswith(("ERROR", "FATAL")) for s in client.lines):
            raise RuntimeError("unclean shutdown or async failure: " + str(client.log))
    print("PASS clean shutdown")


if __name__ == "__main__":
    main()
