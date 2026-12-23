"""Run against an -AssetsOnly output. Negative cases use temporary copies."""
import subprocess
import sys
import tempfile
from pathlib import Path
import shutil

from verify import verify

root = Path(__file__).resolve().parents[1]
assets = Path(sys.argv[1]).resolve()
verify(assets)


def pack(tool, dest, frames, success):
    result = subprocess.run([sys.executable, "-I", "-B", tool, "--isolated", dest, frames],
                            cwd=dest, capture_output=True)
    if success != (result.returncode == 0):
        raise RuntimeError("Unexpected catalog result: "+result.stderr.decode(errors="replace"))


def reject(folder, reason, binary=None):
    try:
        verify(folder, binary)
    except ValueError as error:
        if reason not in str(error):
            raise
    else:
        raise RuntimeError("Expected failure: "+reason)


with tempfile.TemporaryDirectory(prefix="offline-check-") as tmp:
    project = Path(tmp).resolve()
    main, frames = project/"main", project/"frames"
    main.mkdir()
    shutil.copytree(assets/"frames", frames)
    (project/"tools").mkdir()
    tool = project/"tools/catalog.py"
    shutil.copyfile(root/"tools/catalog.py", tool)
    # If the packer accidentally reads its project root, this fake image will mask a missing frame.
    (project/"calendar.2bpp").write_bytes(bytes(30000))
    (frames/"snapshot.json").write_text("invalid sample: must never be read")
    pack(tool, main, frames, True)
    if (main/"cards.bin").read_bytes() != (assets/"main/cards.bin").read_bytes():
        raise RuntimeError("Catalog depends on external data")
    shutil.copyfile(frames/"menu.bin", main/"menu.bin")
    verify(project)
    (frames/"calendar.2bpp").unlink()
    pack(tool, main, frames, False)
    (frames/"calendar.2bpp").write_bytes(b"bad")
    pack(tool, main, frames, False)
    bad = project/"test.bin"
    fake = (b"\xe9NOTE4C terminal ready Refresh done: UTC sync OK"
            +(main/"cards.bin").read_bytes()+(main/"menu.bin").read_bytes())
    for marker in (b"latitude=0",b"N4C_NET",b"AppData"):
        bad.write_bytes(fake+marker)
        reject(project, "Unexpected network", bad)
    (main/"weather_location.h").write_bytes(b"")
    reject(project, "Unexpected input")
    (main/"weather_location.h").unlink()
    (main/"cards.bin").write_bytes((main/"cards.bin").read_bytes()[:-1])
    reject(project, "Catalog layout")
print("PASS isolation, missing/short frames, private markers and catalog corruption")
