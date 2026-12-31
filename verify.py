"""Replay Ridge60 timing evidence with the Python standard library."""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent
EVIDENCE = ROOT / "evidence"


def require(ok, message):
    if not ok:
        raise ValueError(message)


def check_manifest():
    for line in (ROOT / "SOURCE.sha256").read_text().splitlines():
        digest, name = line.split(maxsplit=1)
        path = (ROOT / name).resolve()
        require(ROOT in path.parents, name)
        require(hashlib.sha256(path.read_bytes()).hexdigest() == digest, name)


def replay():
    with tempfile.TemporaryDirectory() as temp:
        for name in ("trailrun2.log", "times.txt", "sequence.txt"):
            shutil.copyfile(EVIDENCE / name, Path(temp) / name)
        subprocess.run([sys.executable, ROOT / "score-trail30.py", temp],
                       stdout=subprocess.PIPE, check=True)
        require((Path(temp) / "minutes.csv").read_bytes() ==
                (EVIDENCE / "minutes.csv").read_bytes(), "minute replay")


def fields(line):
    words = line.split()[1:]
    return dict(zip(words[::2], words[1::2]))


def check_drive(folder, ticks, bluetooth=False):
    log = folder / ("measured.txt" if bluetooth else "trailrun2.log")
    lines = log.read_text().splitlines()
    result, = [fields(s) for s in lines if s.startswith("result ticks ")]
    pcm = [fields(s) for s in lines if s.startswith("PCM sent ")][-1]
    frames = list(map(int, (folder / "sequence.txt").read_text().split()))
    intervals = list(map(int, (folder / "times.txt").read_text().split()))
    require(len(intervals) == ticks == int(result["ticks"]), "tick count")
    require(len(frames) == int(result["rendered"]) == ticks - int(result["dup"]),
            "frame count")
    gaps = [b - a - 1 for a, b in zip(frames, frames[1:])]
    require(min(gaps) >= 0 and min(intervals) >= 0, "invalid sequence")
    require(result["dimensions"] == "640x480" and "scaled 0 output 640x480" in lines,
            "native resolution")
    wall = float(result["wall"])
    require(abs(sum(intervals) / 1e6 - wall) <= (ticks + 1) / 1e6, "timing")
    speed = 100 * ticks / wall / float(result["rate"])
    require(abs(speed - float(result["speed"])) < .0001, "guest speed")
    if bluetooth:
        report = json.loads((folder / "report.json").read_text())
        require(report["ticks"] == ticks and report["flips"] == len(frames)
                and report["duplicates"] == ticks - len(frames)
                and report["missed_refreshes"] == sum(gaps)
                and report["worst_extra"] == max(gaps)
                and report["gap_events"] == sum(g > 0 for g in gaps)
                and report["guest_pct"] == round(speed, 5)
                and report["wall_s"] == wall, "Bluetooth measurements")
        require(report["pcm"] == {k: int(v) for k, v in pcm.items()}, "PCM")
        require(report["inserted_ms"] == round(int(pcm["silence"]) / 44.1, 2),
                "inserted silence")
    print(f"{folder.name}  {speed:.4f}%  {len(frames)} flips  "
          f"{sum(gaps)} missed refreshes  {pcm['xruns']} underruns")


if __name__ == "__main__":
    check_manifest()
    replay()
    check_drive(EVIDENCE, 108000)
    check_drive(EVIDENCE / "native60", 3600)
    check_drive(EVIDENCE / "bt30", 108000, True)
    check_drive(EVIDENCE / "bt4", 14400, True)
