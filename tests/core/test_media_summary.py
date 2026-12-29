"""Self-contained checks for offline capture analysis. No network I/O."""
import io
from pathlib import Path
import struct
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import media_summary as media
from analyze import frames, udp


class MediaChecks(unittest.TestCase):
    def test_payload_extensions(self):
        # One CSRC, a one-word header extension and three trailing padding bytes.
        packet = b"\xb1\x60" + bytes(14) + b"\x10\x00\x00\x01" + bytes(4) + b"abcd\0\0\3"
        self.assertEqual(media.payload_size(packet), 4)
        self.assertIsNone(media.payload_size(packet[:18]))
        self.assertIsNone(media.payload_size(packet[:-1]+b"\0"))
        self.assertIsNone(media.payload_size(b"\x80\xc8"+bytes(32)))

    def test_ipv4_udp(self):
        ip = b"\x45"+bytes(8)+b"\x11\0\0"+b"\x0a\0\0\1\x0a\0\0\2"
        ethernet = bytes(12)+b"\x81\0\0\1\x08\0"
        packet = ethernet + ip + struct.pack("!HHHH", 4000, 4002, 11, 0) + b"abc"
        self.assertEqual(udp(1, packet), (("10.0.0.1",4000),("10.0.0.2",4002),b"abc"))
        self.assertIsNone(udp(1, packet[:-1]))

    def test_pcapng_time_resolution(self):
        def block(kind, data):
            n = 12+len(data)
            return struct.pack("<II",kind,n)+data+struct.pack("<I",n)
        shb = block(0x0a0d0d0a,struct.pack("<IHHq",0x1a2b3c4d,1,0,-1))
        idb = block(1,struct.pack("<HHIHHB3xI",1,0,65535,9,1,9,0))
        epb = block(6,struct.pack("<IIIII",0,0,1250000000,3,3)+b"abc\0")
        self.assertEqual(list(frames(io.BytesIO(shb+idb+epb), timed=True)), [(1,b"abc",1.25)])

    def test_sdp_and_half_open_interval(self):
        a=("10.0.0.1",4000)
        b=("10.0.0.2",4100)
        def msg(line, method, body=b""):
            return line + b"\r\nCall-ID: example\r\nCSeq: 8 " + method + b"\r\n\r\n" + body
        def body(addr):
            return ("m=audio %s RTP/AVP 96\r\nc=IN IP4 %s\r\na=rtpmap:96 speex/16000\r\n"
                    % (addr[1],addr[0])).encode()
        pa=b"\x80\x60" + bytes(10) + b"payload"
        trace=[
            (1,0,a,b,msg(b"INVITE sip:b SIP/2.0",b"INVITE",body(a))),
            (2,1,b,a,msg(b"SIP/2.0 200 OK",b"INVITE",body(b))),
            (3,2,a,b,msg(b"ACK sip:b SIP/2.0",b"ACK")),
            (4,3.999,a,b,pa),(5,4,a,b,pa),(6,5,a,(b[0],4200),pa),(7,13.99,a,b,pa),
            (8,14,a,b,pa),(9,15,b,a,msg(b"BYE sip:a SIP/2.0",b"BYE")),
        ]
        with patch.object(media,"packets",return_value=trace):
            row, = list(media.compare(None,["ex"]))
            self.assertEqual(row[10],"speex/16000")
            self.assertEqual(row[12:16],[5,7,2,14])
            with self.assertRaises(ValueError):
                list(media.compare(None,["ex"],seconds=12))
            with self.assertRaises(ValueError):
                list(media.compare(None,["missing"]))


if __name__ == "__main__":
    unittest.main()
