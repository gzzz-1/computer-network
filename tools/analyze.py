"""Summarize local IPv4/UDP SIP captures. Output can contain private call details."""
from collections import Counter, defaultdict
import argparse
from pathlib import Path
import socket
import struct


def frames(f, timed=False):
    magic = f.read(4)
    if magic in (b"\xd4\xc3\xb2\xa1", b"\xa1\xb2\xc3\xd4", b"\x4d\x3c\xb2\xa1", b"\xa1\xb2\x3c\x4d"):
        endian = "<" if magic[-1] == 0xa1 else ">"
        resolution = 1e-9 if b"\x4d\x3c" in magic or b"\x3c\x4d" in magic else 1e-6
        link, = struct.unpack_from(endian + "I", f.read(20), 16)
        while True:
            header = f.read(16)
            if not header:
                break
            sec, fraction, size = struct.unpack_from(endian + "III", header)
            if size > 16 * 1024 * 1024:
                raise ValueError("invalid PCAP record")
            frame = f.read(size)
            if len(frame) != size:
                raise ValueError("truncated PCAP record")
            yield (link, frame, sec + fraction*resolution) if timed else (link, frame)
        return
    if magic != b"\x0a\x0d\x0d\x0a":
        raise ValueError("expected pcap or pcapng")
    f.seek(0)
    links = []
    while True:
        head = f.read(12)
        if not head:
            break
        if head[:4] == magic:
            endian = "<" if head[8:] == b"\x4d\x3c\x2b\x1a" else ">"
            links.clear()
        kind, size = struct.unpack_from(endian + "II", head)
        if size < 16 or size > 16 * 1024 * 1024:
            raise ValueError("invalid pcapng block")
        body = head[8:] + f.read(size - 12)
        if len(body) != size-8 or body[-4:] != head[4:8]:
            raise ValueError("truncated pcapng block")
        if kind == 1:  # Interface Description Block
            unit, offset, pos = 1e-6, 0, 8
            while pos + 4 <= len(body)-4:
                code, count = struct.unpack_from(endian + "HH", body, pos)
                pos += 4
                if not code:
                    break
                if code == 9 and count == 1:
                    value = body[pos]
                    unit = (2. if value & 128 else 10.) ** -(value & 127)
                elif code == 14 and count == 8:
                    offset, = struct.unpack_from(endian + "q", body, pos)
                pos += (count + 3) & ~3
            links.append((struct.unpack_from(endian + "H", body)[0], unit, offset))
        elif kind in (2, 6):  # Packet Block or Enhanced Packet Block
            interface, = struct.unpack_from(endian + ("H" if kind == 2 else "I"), body)
            length, = struct.unpack_from(endian + "I", body, 12)
            link, unit, offset = links[interface]
            hi, lo = struct.unpack_from(endian + "II", body, 4)
            stamp = ((hi << 32) + lo) * unit + offset
            yield (link, body[20:20 + length], stamp) if timed else (link, body[20:20 + length])
        elif kind == 3:  # Simple Packet Block
            yield (links[0][0], body[4:-4], None) if timed else (links[0][0], body[4:-4])


def udp(link, frame):
    if link == 252:  # Wireshark Upper PDU, as recorded by the Qt loopback test
        fields, pos = {}, 0
        while pos+4 <= len(frame):
            tag, length = struct.unpack_from("!HH", frame, pos)
            pos += 4
            if tag == 0:
                break
            fields[tag] = frame[pos:pos+length]
            pos += length
        if any(len(fields.get(k,b"")) != 4 for k in (20,21,24,25,26)) or fields[24] != b"\0\0\0\3":
            return
        return ((socket.inet_ntoa(fields[20]), int.from_bytes(fields[25],"big")),
                (socket.inet_ntoa(fields[21]), int.from_bytes(fields[26],"big")), frame[pos:])
    if link == 1:  # Ethernet, including VLANs
        if len(frame) < 14:
            return
        pos = 14
        while frame[pos-2:pos] in (b"\x81\x00", b"\x88\xa8"):
            pos += 4
        if frame[pos-2:pos] != b"\x08\x00":
            return
    elif link in (0, 108):
        pos = 4
    elif link in (101, 228):
        pos = 0
    else:
        return
    ip = frame[pos:]
    if len(ip) < 28 or ip[0] >> 4 != 4 or ip[9] != 17 or (ip[6] & 0x3f) or ip[7]:
        return
    off = (ip[0] & 15) * 4
    if off < 20 or len(ip) < off + 8:
        return
    src, dst, size = struct.unpack_from("!HHH", ip, off)
    if size < 8 or off + size > len(ip):
        return
    return (socket.inet_ntoa(ip[12:16]), src), (socket.inet_ntoa(ip[16:20]), dst), ip[off+8:off+size]


def summary(path):
    groups = defaultdict(list)
    streams = Counter()
    ports = set()
    with path.open("rb") as f:
        for num, (link, data) in enumerate(frames(f), 1):
            packet = udp(link, data)
            if not packet:
                continue
            src, dst, payload = packet
            if len(payload) >= 12 and payload[0] >> 6 == 2:
                if not 192 <= payload[1] <= 223:
                    streams[src, dst, payload[1] & 127] += 1
                continue
            headers, _, body = payload.partition(b"\r\n\r\n")
            if b"SIP/2.0" not in headers[:256]:
                continue
            lines = headers.decode("utf8", "replace").splitlines()
            fields = {}
            for line in lines[1:]:
                key, _, value = line.partition(":")
                fields[key.lower()] = value.strip()
            cid = fields.get("call-id", fields.get("i"))
            if not cid:
                continue
            groups[cid].append("#%d %s:%d -> %s:%d  %s  [CSeq %s]" %
                               (num, *src, *dst, lines[0], fields.get("cseq", "?")))
            for item in body.decode("utf8", "replace").splitlines():
                if item.startswith(("c=", "m=", "a=rtpmap:", "a=fmtp:", "a=send", "a=recv", "a=inactive", "a=rtcp:")):
                    groups[cid].append("    " + item)
                if item.startswith(("m=audio ", "m=video ")):
                    parts = item.split()
                    if len(parts) > 1 and parts[1].isdigit():
                        ports.add(int(parts[1]))
    for index, (cid, rows) in enumerate(groups.items(), 1):
        yield "\n[%d] Call-ID %s" % (index, cid)
        yield from rows
    yield "\nRTP candidates by direction and payload type (entire capture)"
    for (src, dst, pt), count in streams.items():
        if dst[1] in ports:
            yield "%s:%d -> %s:%d  PT=%d  packets=%d" % (*src, *dst, pt, count)
    if not groups:
        raise ValueError("no supported SIP packets found")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("capture", type=Path)
    parser.add_argument("-o", "--output", type=Path)
    args = parser.parse_args()
    report = "\n".join(summary(args.capture)) + "\n"
    if args.output:
        if args.output.resolve() == args.capture.resolve():
            parser.error("output must differ from input")
        args.output.write_text(report, encoding="utf-8")
    else:
        print(report)
