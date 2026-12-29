"""Compare equal RTP payload windows in this client's straight IPv4/UDP calls."""
import argparse
import csv
from collections import defaultdict
from pathlib import Path
import struct
import sys

# The embeddable Python distribution uses an isolated sys.path.
sys.path.insert(0, str(Path(__file__).resolve().parent))
from analyze import frames, udp


def packets(path):
    with path.open("rb") as f:
        for i, (link, data, stamp) in enumerate(frames(f, timed=True), 1):
            packet = udp(link, data)
            if packet and stamp is not None:
                yield (i, stamp, *packet)


def offers(body, host):
    """Return the receive endpoints from a client SDP offer or answer."""
    current, address, result = None, host, {}
    for line in body.splitlines():
        if line.startswith("m="):
            parts = line[2:].split()
            current = None
            if len(parts) >= 4 and parts[0] in ("audio", "video") and parts[1].isdigit() and int(parts[1]):
                current = [address, int(parts[1]), {}]
                result[parts[0]] = current
        elif line.startswith("c=IN IP4 "):
            if current is None:
                address = line[9:].strip()
            else:
                current[0] = line[9:].strip()
        elif current and line.startswith("a=rtpmap:"):
            pt, _, codec = line[9:].partition(" ")
            if pt.isdigit():
                current[2][int(pt)] = codec
    return result


def find_calls(path):
    calls = defaultdict(dict)
    for i, t, src, dst, packet in packets(path):
        if not packet.startswith((b"INVITE ", b"SIP/2.0 200 ", b"ACK ", b"BYE ")):
            continue
        header, _, body = packet.partition(b"\r\n\r\n")
        lines = header.decode("utf8", "replace").splitlines()
        fields = {k.lower(): v.strip() for k, _, v in (line.partition(":") for line in lines[1:])}
        cid = fields.get("call-id", fields.get("i"))
        seq = fields.get("cseq", "").split()
        if not cid or len(seq) != 2:
            continue
        call = calls[cid]
        if lines[0].startswith("INVITE ") and "seq" not in call:
            call.update(seq=seq[0], caller=offers(body.decode("ascii", "replace"), src[0]))
        elif seq == [call.get("seq"), "INVITE"] and lines[0].startswith("SIP/2.0 200 "):
            call.setdefault("callee", offers(body.decode("ascii", "replace"), src[0]))
        elif seq == [call.get("seq"), "ACK"] and "callee" in call:
            call.setdefault("ack", (i, t))
        elif lines[0].startswith("BYE ") and "ack" in call:
            call.setdefault("bye", (i, t))
    return calls


def payload_size(data):
    if len(data) < 12 or data[0] >> 6 != 2 or 192 <= data[1] <= 223:
        return None
    start = 12 + 4 * (data[0] & 15)
    if data[0] & 16:  # extension header and 32-bit words
        if start+4 > len(data):
            return None
        start += 4 + 4 * struct.unpack_from("!H", data, start+2)[0]
    end = len(data)
    if data[0] & 32:
        if not data[-1]:
            return None
        end -= data[-1]
    return end-start if end >= start else None


def compare(path, prefixes, offset=2.0, seconds=10.0):
    calls = find_calls(path)
    windows = {}
    routes = defaultdict(list)
    for prefix in prefixes:
        found = [cid for cid in calls if cid.startswith(prefix)]
        if len(found) != 1:
            raise ValueError("expected a unique Call-ID prefix: " + prefix)
        cid = found[0]
        call = calls[cid]
        if cid in windows:
            raise ValueError("repeated call: " + cid)
        if "bye" not in call or call["bye"][1]-call["ack"][1] < offset+seconds:
            raise ValueError("need a successful call with ACK, full time window and BYE: " + cid)
        start = call["ack"][1] + offset
        windows[cid] = (call["ack"][0], call["bye"][0])
        for kind in call["caller"].keys() & call["callee"].keys():
            a, b = call["caller"][kind], call["callee"][kind]
            for source, target, way in ((a, b, "caller→callee"), (b, a, "callee→caller")):
                routes[tuple(source[:2]), tuple(target[:2])].append(
                    (start, cid, way, kind, target[2]))
    counts = defaultdict(list)
    for i, t, src, dst, packet in packets(path):
        for start, cid, way, kind, mapping in routes.get((src, dst), []):
            if start <= t < start+seconds:
                size = payload_size(packet)
                if size is None:
                    continue
                pt = packet[1] & 127
                ssrc, = struct.unpack_from("!I", packet, 8)
                key = (cid, way, kind, src, dst, pt, mapping.get(pt, "PT %d" % pt), ssrc)
                counts[key].append((i, size))
    for cid in windows:
        if not any(key[0] == cid for key in counts):
            raise ValueError("no RTP matches SDP in time window: " + cid)
    for key, items in sorted(counts.items()):
        cid, way, kind, src, dst, pt, codec, ssrc = key
        size = sum(row[1] for row in items)
        yield [cid, *windows[cid], offset, seconds, way, kind, "%s:%d" % src, "%s:%d" % dst,
               pt, codec, "0x%08x" % ssrc, items[0][0], items[-1][0], len(items), size,
               "%.4f" % (8*size/(1000*seconds))]


COLUMNS = "Call-ID ackFrame byeFrame offsetSec windowSec direction medium source destination PT codec SSRC firstFrame lastFrame packets payloadBytes kbitPerSec".split()

if __name__ == "__main__":
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("capture", type=Path)
    args.add_argument("call_ids", nargs="+", help="full Call-ID or unique prefix")
    args.add_argument("--offset", type=float, default=2)
    args.add_argument("--seconds", type=float, default=10)
    args.add_argument("-o", "--output", type=Path)
    opts = args.parse_args()
    if not (opts.seconds > 0 and opts.offset >= 0):
        args.error("seconds must be positive, offset nonnegative")
    if opts.output and opts.output.resolve() == opts.capture.resolve():
        args.error("output must differ from input")
    try:
        rows = list(compare(opts.capture, opts.call_ids, opts.offset, opts.seconds))
    except (OSError, ValueError, struct.error) as exc:
        args.error(str(exc))
    if opts.output:
        with opts.output.open("w", encoding="utf-8-sig", newline="") as f:
            csv.writer(f).writerows([COLUMNS] + rows)
    else:
        csv.writer(sys.stdout, lineterminator="\n").writerows([COLUMNS] + rows)
