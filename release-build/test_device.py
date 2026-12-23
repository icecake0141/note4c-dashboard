"""Synthetic flash only. No serial access."""
import hashlib
import struct
import tempfile
import unittest
from pathlib import Path
import device_setup as d


def image():
    data=bytearray(256)
    data[:2]=bytes([233,1])
    data[12]=9
    data[23]=1
    struct.pack_into("<I",data,28,208)
    data[32:36]=bytes.fromhex("3254cdab")
    data[80:96]=b"note4c_terminal".ljust(16,b"\0")
    data[112:133]=b"NOTE4C terminal ready"
    return bytes(data)+hashlib.sha256(data).digest()


class Flash:
    def __init__(self):
        self.data=bytearray(b"\xff"*d.SIZE)
        entries=[(1,2,0x9000,0x4000),(1,0,0xd000,8192),(1,1,0xf000,4096),
                 (0,16,d.APP,d.CAPACITY),(0,17,d.SPARE,d.CAPACITY),(1,130,0x800000,0x800000)]
        table=b"".join(struct.pack("<HBBII16sI",0x50aa,*row,b"demo",0) for row in entries)
        self.write(d.TABLE,table+b"\xeb\xeb"+14*b"\xff"+hashlib.md5(table).digest())
        self.write(d.SELECTOR-d.SECTOR,d.selector(1))
        self.write(0,image())
        self.write(d.APP,image())
    def write(self,pos,data):
        self.data[pos:pos+len(data)]=data
    def read(self,pos,length):
        return bytes(self.data[pos:pos+length])
    def erase(self,pos,length):
        self.write(pos,b"\xff"*length)


class Test(unittest.TestCase):
    def setUp(self):
        self.flash=Flash()
        self.backup=bytes(self.flash.data)
        self.args=self.flash,self.backup,image(),d.digest(image())

    def test_roundtrip(self):
        d.change(*self.args,False)
        self.assertEqual(self.flash.read(d.SELECTOR,d.SECTOR),d.selector(2))
        with self.assertRaises(ValueError):
            d.change(*self.args,False)
        d.change(*self.args,True)
        self.assertEqual(self.flash.data,self.backup)

    def test_corrupt(self):
        for pos in (0,d.TABLE,d.APP,d.SELECTOR,d.SPARE):
            self.flash.data[pos]^=1
            with self.assertRaises(ValueError):
                d.layout(self.flash.data)
            with self.assertRaises(ValueError):
                d.change(*self.args,False)
            self.flash.data[pos]^=1
        with self.assertRaises(ValueError):
            d.validate_app(image(),"0"*64)

    def test_readback(self):
        self.flash.write=lambda pos,data: None
        with self.assertRaisesRegex(ValueError,"Readback"):
            d.change(*self.args,False)
        self.assertEqual(self.flash.data,self.backup)

    @unittest.skipUnless(d.sys.platform=="win32","Windows DPAPI")
    def test_backup(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder=Path(tmp)
            d.save_backup(self.flash,folder,"010203040506")
            self.assertEqual(d.load_backup(folder),("010203040506",self.backup))
            self.assertNotEqual((folder/"flash.dpapi").read_bytes(),self.backup)
            (folder/"flash.dpapi").write_bytes(b"broken")
            with self.assertRaises(OSError):
                d.load_backup(folder)


if __name__=="__main__":
    unittest.main()
