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
rules = {
    "path": r"(?i)(?:\b[a-z]:[\\/]|\\\\[a-z]|/(?:home|users|mnt|private|volumes|var|tmp)/|[~]/|file[:]//)",
    "address": r"(?i)(?:\b(?:\d{1,3}\.){3}\d{1,3}\b|(?:[a-f0-9]{2}[:-]){5}[a-f0-9]{2}|\b[\w.-]+\.local\b|\bCOM\d+\b)",
    "contact": r"[\w.+-]+@[\w.-]+\.\w+",
    "credential": r"(?i)(?:[s]sid|[p]assword|[p]assphrase|api[_-]?key|access[_-]?token|hue[_-]?bridge|BEGIN [A-Z ]*PRIVATE KEY)",
    "opaque data": r"[A-Za-z0-9+/=_-]{64,}",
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
            if re.search(pattern, line):
                print(f"{path}:{number} {label}")
                bad = True
        for url in re.findall(r'https?://[^\s)"<>]+', line):
            if (path, url) not in {
                ("README.en.md", "https:" + "//wiki.zectrix.com/en/hardware/note4c/quick-start"),
                ("docs/overview.en.svg", "http:" + "//www.w3.org/2000/svg"),
                ("README.md", "https:" + "//wiki.zectrix.com/en/hardware/note4c/quick-start"),
                ("docs/overview.svg", "http:" + "//www.w3.org/2000/svg"),
            }:
                print(f"{path}:{number} unexpected URL")
                bad = True
if bad or seen != allowed:
    sys.exit("Review the staged snapshot")
print(f"PASS {len(seen)} staged files")
