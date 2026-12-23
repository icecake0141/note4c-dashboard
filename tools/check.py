"""Check staged paths and UTF-8 content without printing matched data."""
import re
import subprocess
import sys

def git(*args):
    return subprocess.check_output(["git", *args])

allowed = {
    "README.en.md", "docs/overview.en.svg",
    ".gitignore", ".gitattributes", "README.md", "demo/index.html",
    "docs/overview.svg", "tools/check.py", "tests/controller.c", "tests/dashboard.c",
    *("firmware/" + name for name in (
        "battery.h", "controller.c", "controller.h", "power_stats.h",
        "schedule.h", "study.c", "terminal.c", "terminal.h", "vocabulary.h"
    )),
}
allowed.update("""SETUP.en.md
SETUP.md
fast-test/LICENSE-waveform.txt
fast-test/main/lut.h
firmware/CMakeLists.txt
firmware/board.defaults
firmware/datetime_ui.c
firmware/datetime_ui.h
firmware/main/battery.c
firmware/main/cues.h
firmware/main/device.c
firmware/main/feeds.c
firmware/main/feeds.h
firmware/main/live.h
firmware/main/online.h
firmware/main/panel.c
firmware/main/panel.h
firmware/main/placement.h
firmware/main/room_settings.h
firmware/main/water.h
firmware/note4c.csv
firmware/vocabulary.c
release-build/CMakeLists.txt
release-build/README.en.md
release-build/README.md
release-build/WEATHER.en.md
release-build/WEATHER.md
release-build/build.ps1
release-build/device_setup.py
release-build/frames.ps1
release-build/offline.c
release-build/profile.h
release-build/sample.txt
release-build/setup_weather.py
release-build/test_build.py
release-build/test_device.py
release-build/test_profile.c
release-build/test_weather.py
release-build/tones.c
release-build/verify.py
release-build/weather.c
release-build/weather.h
release-build/weather_view.c
tools/catalog.py
tools/glyphs.ps1
tools/ink-text.ps1
tools/word-font.ps1
tools/words.py""".split())
rules = {
    "path": r"(?i)(?:\b[a-z]:[\\/]|\\\\[a-z]|/(?:home|users|mnt|private|volumes|var|tmp)/|[~]/|file[:]//)",
    "address": r"(?i)(?:\b(?:\d{1,3}\.){3}\d{1,3}\b|(?:[a-f0-9]{2}[:-]){5}[a-f0-9]{2}|\b[\w.-]+\.local\b|\bCOM\d+\b)",
    "contact": r"[\w.+-]+@[\w.-]+\.\w+",
    "credential": r"(?i)(?:(?:ssid|password|passphrase|api[_-]?key|access[_-]?token|bridge[_-]?key|psk)[\x22'\s]*[:=]\s*[\x22'][^\x22']+|BEGIN [A-Z ]*PRIVATE KEY|gh[pousr]_|github_pat_|(?:latitude|longitude|lat|lon)[\x22'\s]*[:=]\s*[\x22']?[+-]?\d)",
    "opaque data": r"[A-Za-z0-9+/=_-]{64,}",
}
import hashlib
# Exact synthetic fixtures, scanner patterns and provider URL.
reviewed = {
    ('release-build/test_build.py','credential',"71ba1e66e320af450de54be3522aa82c" "4a39524c47e6bf76adeb0215eb198f6e"),
    ('release-build/test_weather.py','credential',"72a264c29f48f0cb8885bc1f3573c596" "85c07427a9440506be2785ebd375a36d"),
    ('release-build/verify.py','path',"0e43406b78468b8e2e8805c202751c57" "1ab106a23228e0d66bdd912468d61ef6"),
    ('release-build/weather.c','opaque data',"a5cf60de7a87967f58e8fe76dd146b6f" "27d5f3d20f629ad4c0f2ba42a31b2320"),
    ('tools/check.py','credential',"7a28010a890749eede1b62cfaded8d33" "4c430b585c626f705c81613c13be4d8d"),
    ('tools/check.py','opaque data',"dd7c9b09a5b6986bc6041e89c713a19d" "d39a0b0769934035dd8ac742239a4ed6"),
}
bad = False
seen = set()
for item in git("ls-files", "--stage", "-z").split(b"\0"):
    if not item:
        continue
    meta, raw = item.split(b"\t", 1)
    mode, oid, stage = meta.split()
    path = raw.decode("utf-8")
    if path not in allowed or mode != b"100644" or stage != b"0":
        sys.exit("Unexpected staged path, file type or conflict")
    seen.add(path)
    data = git("cat-file", "blob", oid.decode())
    if b"\0" in data or len(data) > 100000:
        sys.exit("Unexpected binary or oversized file")
    for number, line in enumerate(data.decode("utf-8").splitlines(), 1):
        for label, pattern in rules.items():
            if re.search(pattern, line) and (path,label,hashlib.sha256(line.encode()).hexdigest()) not in reviewed:
                print(f"{path}:{number} {label}")
                bad = True
        for url in re.findall(r'https?://[^\s)"<>]+', line):
            if (path, url) not in {
                ('README.en.md', 'https:\x2f\x2fwiki.zectrix.com/en/hardware/note4c/quick-start'),
                ('README.md', 'https:\x2f\x2fwiki.zectrix.com/en/hardware/note4c/quick-start'),
                ('SETUP.en.md', 'https:\x2f\x2flearn.microsoft.com/en-us/windows/win32/api/dpapi/nf-dpapi-cryptprotectdata'),
                ('SETUP.md', 'https:\x2f\x2flearn.microsoft.com/en-us/windows/win32/api/dpapi/nf-dpapi-cryptprotectdata'),
                ('docs/overview.en.svg', 'http:\x2f\x2fwww.w3.org/2000/svg'),
                ('docs/overview.svg', 'http:\x2f\x2fwww.w3.org/2000/svg'),
                ('release-build/WEATHER.en.md', 'https:\x2f\x2fopen-meteo.com/en/docs'),
                ('release-build/WEATHER.en.md', 'https:\x2f\x2fopen-meteo.com/en/docs/geocoding-api'),
                ('release-build/WEATHER.en.md', 'https:\x2f\x2fopen-meteo.com/en/terms'),
                ('release-build/WEATHER.md', 'https:\x2f\x2fopen-meteo.com/en/docs'),
                ('release-build/WEATHER.md', 'https:\x2f\x2fopen-meteo.com/en/docs/geocoding-api'),
                ('release-build/WEATHER.md', 'https:\x2f\x2fopen-meteo.com/en/terms'),
                ('release-build/setup_weather.py', 'https:\x2f\x2fgeocoding-api.open-meteo.com/v1/search?'),
                ('release-build/weather.c', 'https:\x2f\x2fapi.open-meteo.com/v1/forecast?latitude=%.2f&longitude=%.2f'),
                ('release-build/weather.c', 'https:\x2f\x2fdata-api.ecb.europa.eu/service/data/EXR/D.USD+JPY.EUR.SP00.A?lastNObservations=160&format=csvdata'),
                ('release-build/weather.c', 'https:\x2f\x2fwww.am.mufg.jp/fund_file/setteirai/253425.csv'),
                ('release-build/weather.c', 'https:\x2f\x2fwww.pictet.co.jp/content/pamweb/jp/ja/fund/goldh/jcr:content/root/container/container_2102358724/container_149085686/chart.model.json'),
            }:
                print(f"{path}:{number} unexpected URL")
                bad = True
if bad or seen != allowed:
    sys.exit("Review the staged snapshot")
print(f"PASS {len(seen)} staged files")
