"""cut_replay.py RECORDING_STEM FIRST_ROW LAST_ROW OUT.txt
Cuts the TU3Trace pad script rows FIRST..LAST (renumbered from 0) into a port --script-input file and prints the
spawn / marker arguments from the trace (spawn y = TU3 y - 1 as the nate-pop replay used; yaw = the trace yaw column).
Also prints the trace summary (phys state runs, speed) for the cut so the port run can be compared."""
import csv, os, sys
root = r"M:\Skate 3 Modding and saves\Native build\Skate3Recomp-Windows\Mods\TU3Trace\recordings"
stem, first, last, out = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
rows = list(csv.DictReader(open(os.path.join(root, stem + ".trace.tsv"), encoding="utf-8", errors="replace"), delimiter="\t"))
pads = {}
for line in open(os.path.join(root, stem + ".script.txt"), encoding="utf-8", errors="replace"):
    p = line.split()
    if len(p) >= 2 and p[1] == "pad" and p[0].isdigit():
        pads[int(p[0])] = " ".join(p[1:])
with open(out, "w", newline="\n") as f:
    f.write(f"# TU3 recording {stem} rows {first}..{last}, port ticks from 0 (cut_replay.py)\n")
    for t in range(first, last + 1):
        if t in pads:
            f.write(f"{t - first} {pads[t]}\n")
    f.write(f"{last - first + 1} end\n")
r = rows[first]
print(f"--spawn {float(r['x']):.3f},{float(r['y']) - 1:.3f},{float(r['z']):.3f} --spawn-yaw {float(r['yaw_deg']):.2f}")
for k in range(first, last + 1):
    if rows[k - 1]["phys"] == "702" and rows[k]["phys"] in ("500", "100"):
        m = rows[k]
        print(f"marker landing row {k} (k {k - first}): {m['x']},{m['y']},{m['z']} yaw {m['yaw_deg']}")
        break
runs, cur, start = [], None, first
for k in range(first, last + 1):
    p = rows[k]["phys"]
    if p != cur:
        if cur is not None:
            runs.append(f"{cur}x{k - start}")
        cur, start = p, k
runs.append(f"{cur}x{last + 1 - start}")
print("states:", " ".join(runs))
for k in range(first, last + 1):
    if rows[k - 1]["phys"] == "501" and rows[k]["phys"] == "200":
        print("hand-back k", k - first, "speeds", [round(float(rows[min(k + d, len(rows) - 1)]["speed"]), 1) for d in (0, 4, 12, 38)])
