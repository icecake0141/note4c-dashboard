"""NOTE4C Windows setup. Device commands never execute on import."""
import argparse
import ctypes
from ctypes import wintypes
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import sys
import tempfile
import zlib

SIZE = 16 << 20
SECTOR = 4096
TABLE = 0x8000
SELECTOR = 0xe000
APP = 0x20000
SPARE = 0x410000
CAPACITY = 0x3f0000
EMPTY = b"\xff"*SECTOR


def require(ok, message):
    if not ok:
        raise ValueError(message)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def protect(data, decrypt=False):
    """Windows DPAPI, current user scope. Never create a plaintext dump."""
    class Blob(ctypes.Structure):
        _fields_ = [("size",wintypes.DWORD),("data",ctypes.c_void_p)]
    raw=ctypes.create_string_buffer(data)
    source=Blob(len(data),ctypes.addressof(raw))
    result=Blob()
    api=ctypes.windll.crypt32
    fn=api.CryptUnprotectData if decrypt else api.CryptProtectData
    if not fn(ctypes.byref(source),None,None,None,None,1,ctypes.byref(result)):
        raise ctypes.WinError()
    try:
        return ctypes.string_at(result.data,result.size)
    finally:
        ctypes.memset(result.data,0,result.size)
        ctypes.windll.kernel32.LocalFree(ctypes.c_void_p(result.data))


def selector(seq):
    crc=zlib.crc32(struct.pack("<I",seq),0xffffffff)
    return struct.pack("<I20sII",seq,b"\xff"*20,2,crc).ljust(SECTOR,b"\xff")


def image_size(image):
    require(len(image)>=64 and image[0]==0xe9 and 1<=image[1]<=16 and
            image[12:14]==b"\x09\0" and image[23]==1,"Unexpected S3 image")
    pos=24
    for _ in range(image[1]):
        require(pos+8<=len(image),"Truncated segment")
        pos+=8+struct.unpack_from("<I",image,pos+4)[0]
    end=(pos+16)&~15
    require(end+32<=len(image) and hashlib.sha256(image[:end]).digest()==image[end:end+32],
            "Invalid image hash")
    return end+32


def layout(data):
    require(len(data)==SIZE,"Expected 16 MiB")
    table=data[TABLE:TABLE+SECTOR]
    entries=[]
    for pos in range(0,SECTOR,32):
        magic,kind,sub,off,size,name,flags=struct.unpack_from("<HBBII16sI",table,pos)
        if magic==0xebeb:
            require(hashlib.md5(table[:pos]).digest()==table[pos+16:pos+32],"Bad partition table checksum")
            break
        require(magic==0x50aa and not flags,"Unexpected partition flags")
        entries.append((kind,sub,off,size))
    else:
        raise ValueError("No partition checksum")
    require(sorted(entries)==sorted([(1,2,0x9000,0x4000),(1,0,0xd000,0x2000),
        (1,1,0xf000,0x1000),(0,16,APP,CAPACITY),(0,17,SPARE,CAPACITY),
        (1,0x82,0x800000,0x800000)]),"Unsupported partition layout")
    image_size(data[:TABLE])
    image_size(data[APP:APP+CAPACITY])
    first=data[SELECTOR-SECTOR:SELECTOR]
    require(first[:4]==selector(1)[:4] and first[24:32]==selector(1)[24:32] and
            data[SELECTOR:SELECTOR+SECTOR]==EMPTY,"Unexpected boot selection")
    require(data[SPARE:SPARE+CAPACITY]==b"\xff"*CAPACITY,"Spare slot occupied")


def validate_app(app, expected):
    require(digest(app)==expected.lower(),"Application SHA-256 mismatch")
    require(len(app)<=CAPACITY and image_size(app)==len(app),"Wrong application length")
    require(app[32:36]==bytes.fromhex("3254cdab") and
            app[80:112].rstrip(b"\0")==b"note4c_terminal" and
            b"NOTE4C terminal ready" in app,"Not a NOTE4C terminal application")


def save_backup(device,folder,mac):
    first=device.read(0,SIZE)
    second=device.read(0,SIZE)
    require(len(first)==SIZE and first==second,"Flash reads differ")
    encrypted=protect(first)
    with (folder/"flash.dpapi").open("xb") as stream:
        stream.write(encrypted)
    require(protect((folder/"flash.dpapi").read_bytes(),True)==first,"Backup round trip failed")
    meta=dict(model="NOTE4C",mac=mac,bytes=SIZE,sha256=[digest(first),digest(second)])
    with (folder/"verified.json").open("x",encoding="utf8") as stream:
        json.dump(meta,stream)
    return first


def load_backup(folder):
    record=json.loads((folder/"verified.json").read_text(encoding="utf-8-sig"))
    require(record["model"]=="NOTE4C" and record["bytes"]==SIZE,"Unexpected record")
    mac=record["mac"].lower().replace(":","")
    require(re.fullmatch("[0-9a-f]{12}",mac),"Invalid identity")
    data=protect((folder/"flash.dpapi").read_bytes(),True)
    require([digest(data)]*2==record["sha256"],"Backup hash mismatch")
    layout(data)
    return mac,data


def change(device,backup,app,expected,restore):
    layout(backup)
    validate_app(app,expected)
    span=(len(app)+SECTOR-1)//SECTOR*SECTOR
    padded=app.ljust(span,b"\xff")
    current=device.read(0,SIZE)
    require(len(current)==SIZE and current[:0x9000]==backup[:0x9000] and
            current[SELECTOR-SECTOR:SELECTOR]==backup[SELECTOR-SECTOR:SELECTOR] and
            current[APP:SPARE]==backup[APP:SPARE],"Original boot or application changed")
    second=current[SELECTOR:SELECTOR+SECTOR]
    slot=current[SPARE:SPARE+CAPACITY]
    if restore:
        require(second in (selector(2),EMPTY) and slot[:span]==padded and
                slot[span:]==b"\xff"*(CAPACITY-span),"Installed image mismatch")
        if second!=EMPTY:
            device.erase(SELECTOR,SECTOR)
        require(device.read(SELECTOR,SECTOR)==EMPTY,"Boot selection restore failed")
        device.erase(SPARE,span)
        require(device.read(SPARE,span)==b"\xff"*span,"Spare erase failed")
    else:
        require(second==EMPTY and slot==b"\xff"*CAPACITY,"Expected empty OTA slot")
        device.write(SPARE,padded)
        require(device.read(SPARE,span)==padded,"Readback failed before activation")
        device.write(SELECTOR,selector(2))
    require(device.read(SELECTOR-SECTOR,2*SECTOR)==backup[SELECTOR-SECTOR:SELECTOR]+
            (EMPTY if restore else selector(2)),"Selector verification failed")
    require(device.read(APP,CAPACITY)==backup[APP:SPARE],"Original application changed")


class Device:
    def __init__(self,port,expected):
        import esptool
        from esptool.targets.esp32s3 import ESP32S3ROM
        require(esptool.__version__=="5.7.0","Install esptool==5.7.0")
        self.tool=esptool
        self.rom=ESP32S3ROM(port,115200)
        try:
            self.rom.connect(attempts=3)
            info=self.rom.get_security_info()
            require(info["chip_id"]==9 and info["flags"]==0 and
                    not self.rom.get_flash_encryption_enabled() and not self.rom.get_secure_boot_enabled(),
                    "Unsupported chip or security configuration")
            require(bytes(self.rom.read_mac()).hex()==expected,"USB and chip identifiers differ")
            self.esp=self.rom.run_stub()
            esptool.attach_flash(self.esp)
            require(esptool.detect_flash_size(self.esp)=="16MB","Expected 16 MB flash")
            self.esp.change_baud(921600)
        except BaseException:
            self.close()
            raise
    def read(self,offset,size):
        return self.tool.read_flash(self.esp,offset,size,no_progress=True)
    def write(self,offset,data):
        self.tool.write_flash(self.esp,[(offset,data)])
    def erase(self,offset,size):
        self.tool.erase_region(self.esp,offset,size)
    def close(self):
        self.rom._port.close()


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("action",choices=("list","backup","check","install","restore"))
    parser.add_argument("--port")
    parser.add_argument("--folder",type=Path)
    parser.add_argument("--app",type=Path)
    parser.add_argument("--sha256")
    args=parser.parse_args()
    if args.action in ("check","install","restore"):
        require(args.folder,"Specify --folder")
        expected,backup=load_backup(args.folder)
        if args.action=="check":
            print("PASS backup integrity and supported layout")
            return
        require(args.app and args.sha256,"Specify --app and trusted --sha256")
        app=args.app.read_bytes()
        validate_app(app,args.sha256)
    from serial.tools import list_ports
    candidates=[p for p in list_ports.comports() if (p.vid,p.pid)==(0x303a,0x1001) and p.serial_number]
    if args.action=="list":
        print("ESP USB candidates (confirm the four-color model visually):",
              ", ".join(p.device for p in candidates) or "none")
        return
    require(len(candidates)==1 and candidates[0].device==args.port,"Connect one matching device")
    mac=candidates[0].serial_number.replace(":","").lower()
    require(re.fullmatch("[0-9a-f]{12}",mac),"No usable USB identity")
    if args.action!="backup":
        require(mac==expected,"Backup belongs to another device")
    phrase=f"{args.action.upper()} NOTE4C {args.port}"
    require(input(f"Confirm four-color NOTE4C. Type {phrase} to proceed: ")==phrase,"Cancelled")
    device=Device(args.port,mac)
    try:
        if args.action=="backup":
            base=Path(os.environ["LOCALAPPDATA"])/"NOTE4C"/"backups"
            base.mkdir(parents=True,exist_ok=True)
            folder=Path(tempfile.mkdtemp(prefix="backup-",dir=base))
            data=save_backup(device,folder,mac)
            print("Backup verified:",folder)
            layout(data)
            print("Supported layout")
        else:
            change(device,backup,app,args.sha256,args.action=="restore")
            print("Verified. Reconnect USB.")
    finally:
        device.close()


if __name__=="__main__":
    try:
        main()
    except Exception as err:
        sys.exit(f"Stopped: {err}")
