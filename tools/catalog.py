from pathlib import Path
import struct
import sys
import json
from datetime import datetime

isolated = sys.argv[1:2] == ["--isolated"]
if isolated:
    if len(sys.argv) != 4:
        raise SystemExit("Usage: catalog.py --isolated DEST FRAMES")
    dest, sample = map(Path, sys.argv[2:])
    root = sample
else:
    root = Path(__file__).resolve().parents[1]
    dest = Path(sys.argv[1])
    sample = Path(sys.argv[2]) if len(sys.argv)>2 else root


def compress(frame):
    if len(frame) != 30000:
        raise ValueError("Frame length mismatch")
    out = bytearray()
    i = 0
    while i < len(frame):
        start = i
        while i < len(frame) and i-start < 128 and frame[i] == frame[start]:
            i += 1
        if i-start >= 3:
            out.extend((127+i-start,frame[start]))
        else:
            while i < len(frame) and i-start < 128 and frame[i:i+3] != frame[i:i+1]*3:
                i += 1
            out.append(i-start-1)
            out.extend(frame[start:i])
    return out


names = ["funds","weather","equity","gold","fx","calendar"]
names.extend(f"{market}-{period}" for period in ("month","half","day")
             for market in ("equity","gold","fx"))
frames = []
for name in names:
    for suffix in ("", "-dark"):
        path = (root if name == "calendar" else sample) / f"{name}{suffix}.2bpp"
        if isolated and (path.resolve() != path.absolute() or not path.is_file()):
            raise ValueError(f"Missing or linked sample: {path.name}")
        frames.append(path.read_bytes())

blocks = list(map(compress,frames))
offsets = [4*(len(blocks)+2)]
for b in blocks:
    offsets.append(offsets[-1]+len(b))
header = struct.pack(f"<{len(offsets)+1}I",len(blocks),*offsets)
(dest/"cards.bin").write_bytes(header+b"".join(blocks))
(dest/"expected.raw").write_bytes(b"".join(frames))
if not isolated and len(sys.argv)>2:
    data=json.loads((sample/"snapshot.json").read_text(encoding="utf-8-sig"))
    rows=[]
    for rise,setting in zip(data["daily"]["sunrise"],data["daily"]["sunset"]):
        a,b=map(datetime.fromisoformat,(rise,setting))
        rows.append(f"{{{a:%Y%m%d},{60*a.hour+a.minute},{60*b.hour+b.minute}}}")
    if not rows:raise ValueError("No sample day/night times")
    (dest/"sun.h").write_text("static const int sun[][3]={"+",".join(rows)+"};\n",encoding="ascii")
print(f"{len(frames)} screens: {len(frames)*30000} -> {offsets[-1]} bytes")
