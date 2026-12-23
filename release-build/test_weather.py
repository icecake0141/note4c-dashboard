"""Offline tests. Run with --wire to pipe synthetic packets to test_profile.c."""
import io
import json
import struct
import sys
import unittest
import zlib
from types import SimpleNamespace
from unittest.mock import patch

import setup_weather as setup


def vectors():
    valid=setup.packet("見本","test-only","-12.345","45.67")
    yield valid
    yield setup.packet("","","","",clear=True)
    yield valid[:1]+b"f"+valid[2:]
    for data in (struct.pack("<32s64sii",b"example",b"test-only",9001,0),
                 struct.pack("<32s64sii",b"example",b"short",0,0),
                 struct.pack("<32s64sii",b"a\0b",b"test-only",0,0)):
        data += bytes(4)
        yield b"V"+(data+struct.pack("<I",zlib.crc32(data))).hex().encode()+b"\n"


class Port:
    def __init__(self,*messages):
        self.lines=iter(messages)
        self.writes=[]
    def open(self): pass
    def __enter__(self): return self
    def __exit__(self,*args): pass
    def reset_input_buffer(self): pass
    def write(self,b):
        self.writes.append(b)
        return len(b)
    def readline(self):
        return b"I N4Csetup: "+next(self.lines)+b"\n"


class Tests(unittest.TestCase):
    def test_markets(self):
        with self.assertRaises(setup.SetupError):
            setup.packet("x","test-only","0","0",markets=1)
        self.payload=setup.packet("x","test-only","0","0",markets=10)
        port=Port(self.hello,b"saved",b"connected",b"weather ok",b"market 1 ok",b"market 3 failed")
        self.assertIn("全世界株式 成功、米ドル／円 失敗",self.send(port))

    def setUp(self):
        self.id="010203040506"
        self.device=SimpleNamespace(serial_number=self.id,device="mock")
        self.payload=next(vectors())
        self.events=[]
        self.hello=b"NOTE4C weather v3"

    def send(self,port,ports=None,clear=False):
        with patch.object(setup.time,"sleep"):
            return setup.transfer(self.id,setup.packet("","","","",clear=True) if clear else self.payload,
                                  self.events.append,lambda **kw:port,ports or (lambda:[self.device]),clear)

    def test_success(self):
        port=Port(self.hello,b"saved",b"connected",b"weather ok")
        self.assertIn("設定完了",self.send(port))
        self.assertEqual(b"".join(port.writes),b"?"+self.payload)
        self.assertNotIn("test-only",repr(self.events))
        self.assertNotIn("45.67",repr(self.events))

    def test_wrong_or_swapped_device(self):
        for devices in ([],[self.device]*2):
            with self.assertRaises(setup.SetupError):
                self.send(Port(),lambda:devices)
        port=Port(self.hello)
        with self.assertRaises(setup.SetupError):
            self.send(port,iter([[self.device],[]]).__next__)
        self.assertEqual(port.writes,[b"?"])

    def test_old_protocol(self):
        port=Port(*([b"setup v1"]*20))
        with patch.object(setup.time,"monotonic",side_effect=range(200)):
            with self.assertRaises(setup.SetupError): self.send(port)
        self.assertEqual(port.writes,[b"?"]*12)

    def test_errors(self):
        for replies in ((b"rejected",),(b"saved",b"wifi failed"),
                        (b"saved",b"connected",b"weather failed"),
                        (b"saved",b"connected",b"time failed")):
            with self.assertRaises(setup.SetupError): self.send(Port(self.hello,*replies))

    def test_clear(self):
        port=Port(self.hello,b"cleared")
        self.assertIn("消去",self.send(port,clear=True))
        self.assertEqual(b"".join(port.writes[1:]),list(vectors())[1])

    def test_input(self):
        for args in (("","test-only","0","0"),("例"*11,"test-only","0","0"),
                     ("a","1234567","0","0"),("a","x"*64,"0","0"),
                     ("a","test-only","91","0"),("a","test-only","0","-181"),
                     ("a","test-only","nan","0"),("a","test-only","1&x","0")):
            with self.assertRaises(setup.SetupError):setup.packet(*args)
        self.assertEqual(len(setup.packet("a"*32,"b"*63,"-90","180")),226)

    def test_geocoding(self):
        def fake(url,timeout):
            self.assertIn("countryCode=JP",url)
            self.assertNotIn("test-only",url)
            return io.BytesIO(json.dumps({"results":[{"country_code":"US"},
                {"country_code":"JP","name":"見本","latitude":12.341,"longitude":45.67}]}).encode())
        self.assertEqual(setup.search("見本",fake)[0][1:],("12.34","45.67"))


if __name__=="__main__":
    if "--wire" in sys.argv:
        sys.stdout.buffer.write(b"".join(vectors()))
    else:
        unittest.main()
