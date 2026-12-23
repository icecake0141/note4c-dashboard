"""Validate the selected release mode before copying the application image."""
import os
import re
import struct
import sys
import zlib
from pathlib import Path


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def unpack(block):
    pos = 0
    out = bytearray()
    while pos < len(block):
        tag = block[pos]
        pos += 1
        count = 1 + (tag & 127)
        n = 1 if tag & 128 else count
        require(pos+n <= len(block) and len(out)+count <= 30000, "Invalid RLE")
        out.extend(block[pos:pos+n] * (count if tag & 128 else 1))
        pos += n
    require(len(out) == 30000, "Frame size")
    return bytes(out)


def preview(frames, menu):
    """Render the actual 2-bit assets without a browser or external image libraries."""
    def chunk(tag, data):
        return struct.pack(">I", len(data))+tag+data+struct.pack(">I", zlib.crc32(tag+data))

    pages = [frames[0], frames[1][:18000]+menu[48000:60000], frames[2], frames[12]]
    rows = b"".join(b"\0"+b"".join(pages[j][y*100:y*100+100] for j in (i,i+1))
                    for i in (0,2) for y in range(300))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB",800,600,2,3,0,0,0))
            + chunk(b"PLTE",bytes.fromhex("000000ffffffffff00ff0000"))
            + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def verify(project, binary=None, mode="offline"):
    main = project / "main"
    weather = mode == "weather"
    for file in ("weather.c","weather_view.c","profile.h","weather_glyphs.h","weather.h","feeds.c"):
        require((main/file).is_file() == weather, "Unexpected weather build inputs")
    for name in ("weather_location.h", "sun.h", "snapshot.json", "chimes.h",
                 "online.c", "live.c", "grand.pcm", "water_music.h"):
        require(not (main/name).exists() and not (project/name).exists(), "Unexpected input: "+name)
    fast=(main/"menu_lut.h").is_file()
    sound=(main/"tones.c").is_file()
    if fast: require((project/"LICENSE-waveform.txt").is_file(), "Missing waveform notice")
    if (main/"idf_component.yml").exists():
        require(sound and (main/"idf_component.yml").read_text().strip()=="dependencies:\n  espressif/esp_codec_dev: '1.5.11'", "Unexpected dependency")
    data = (main/"cards.bin").read_bytes()
    count, *offsets = struct.unpack_from("<32I", data)
    require(count == 30 and offsets[0] == 128 and offsets[-1] == len(data), "Catalog layout")
    frames = [unpack(data[a:b]) for a,b in zip(offsets,offsets[1:])]
    require(len(set(frames)) == 30, "Duplicate screens")
    require(b"".join(frames) == (main/"expected.raw").read_bytes(), "Catalog mismatch")
    menu = (main/"menu.bin").read_bytes()
    require(len(menu)==72000 and len({menu[i:i+12000] for i in range(0,72000,12000)})==6,
            "Invalid menu")
    require(not any(b & 0x55 for b in menu), "Unexpected menu ink")
    (project/"preview.png").write_bytes(preview(frames, menu))
    print("PASS",mode,"assets: 30 frames and 6 menu selections")
    if binary:
        image = binary.read_bytes()
        require(image[:1]==b"\xe9" and len(image)<=0x3f0000, "Invalid application image")
        for marker in (data,menu,b"NOTE4C terminal ready",b"Refresh done:",b"UTC sync OK"):
            require(marker in image, "Missing device code or demo data")
        lower = image.lower()
        require((b"fast frame prepared" in lower)==fast, "Fast menu mode mismatch")
        require((b"n4c-tone" in lower)==sound, "Tone mode mismatch")
        for marker in (b"open-meteo",b"note4c weather v3",b"n4c_weather"):
            require((marker in lower)==weather, "Wrong network build")
        if weather:
            require(b"latitude=%.2f&longitude=%.2f" in lower, "Missing runtime location")
            require(not re.search(rb"(latitude|longitude)=[+-]?\d",lower),"Fixed weather location")
        else:
            require(b"latitude=" not in lower and b"longitude=" not in lower, "Unexpected network configuration")
        for token in (b"n4c_net",b"n4ccue",
                      b"onedrive",b"appdata",b"/users/",b"\\users\\"):
            require(token not in lower, "Unexpected network or workstation marker")
        for key in ("USERNAME","COMPUTERNAME"):
            value=os.getenv(key,"")
            if len(value)>=4:
                require(value.lower().encode() not in lower, "Host identifier found")
        require(not re.search(rb"[a-z]:[\\/][a-z0-9_.-]{3,}[\\/]", lower), "Absolute path found")
        print("PASS",mode,"application image:", len(image), "bytes")


if __name__ == "__main__":
    import argparse
    parser=argparse.ArgumentParser()
    parser.add_argument("project",type=Path)
    parser.add_argument("binary",type=Path,nargs="?")
    parser.add_argument("--mode",choices=("offline","weather"),default="offline")
    verify(**vars(parser.parse_args()))
