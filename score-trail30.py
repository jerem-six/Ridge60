"""Score a finished 108000-tick Ridge60 drive, with queue-inclusive total time."""
from pathlib import Path
import csv, re, sys

root = Path(sys.argv[1])
lines = (root / "trailrun2.log").read_text().splitlines()
seq = [int(x) for x in (root / "sequence.txt").read_text().split()]
intervals = [int(x) for x in (root / "times.txt").read_text().split()]
result, = [s for s in lines if s.startswith("result ticks ")]
fields = result.split()[1:]
summary = dict(zip(fields[::2], fields[1::2]))
assert len(intervals) == int(summary["ticks"]) == 108000
assert len(seq) == int(summary["rendered"]) == 108000-int(summary["dup"])
assert all(b>a for a,b in zip(seq,seq[1:]))
assert summary["dimensions"]=="640x480" and "scaled 0 output 640x480" in lines
assert any("rivals |" in s for s in lines)
assert any("PCM plughw:CARD=Codec" in s for s in lines)
samples = {}
roads = {}
for line in lines:
    w = line.split()
    if line.startswith("progress "):
        samples[int(w[1])] = (int(w[3]),int(w[-1])/1000)
    if line.startswith("road "):
        roads[int(w[1])] = (int(w[2]),int(w[3]))
rate = float(summary["rate"])
prev = total = 0
rows = []
for m in range(1,31):
    start = (m-1)*3600
    end = m*3600
    frames = samples[end][0]
    extra = seq[frames-1] - (seq[prev-1] if prev else seq[0]-1) - (frames-prev)
    total += extra
    seconds = sum(intervals[start:end])/1e6
    temp = max(samples[i][1] for i in range(start+300,end+1,300))
    positions = [v for t,v in roads.items() if start<t<=end]
    rows.append([m,round(seconds,4),round(360000/(seconds*rate),3),frames-prev,
                 3600-frames+prev,extra,temp,positions[-1][0],positions[-1][1]])
    prev = frames
assert total == seq[-1]-seq[0]+1-len(seq)
assert abs(sum(intervals)/1e6-float(summary["wall"])) < .11
with (root / "minutes.csv").open("w",newline="") as f:
    writer = csv.writer(f)
    writer.writerow(["minute","runner_s_truncated_us","approx_speed_pct","flips",
                     "duplicates","extra_refreshes","max_sample_C","route","point"])
    writer.writerows(rows)
print(result)
print("extra refreshes", total, "minutes with gaps", sum(x[5]>0 for x in rows))
print("slowest approximate minute", min(rows,key=lambda x:x[2]))
print("route endpoints", [s for s in lines if s.startswith("reached ")][:12])
print("highest summit index",max(p for r,p in roads.values() if r==4))
print([s for s in lines if s.startswith("PCM sent")][-1])
