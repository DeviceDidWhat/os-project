#!/usr/bin/env python3
"""Slots examined by an absent-key lookup vs table load, measured vs theory.

usage: tools/plot_probes.py [measurements/probes_seed*.log] [-o graphs/probes.png]

Each log comes from `effecttest probes SEED` on the kernel built with
EFFECT_PROBE_LOG=1. Between "LOAD c=<entries> n=<slots>" and "ENDLOAD" the
kernel printed one "PROBE n=<slots examined> found=0" per absent-key lookup;
PROBE lines outside those markers (the inserts themselves) are ignored.
Theory (Knuth, linear probing, unsuccessful search): 0.5 * (1 + 1/(1-a)^2).
"""
import glob
import re
import sys
from collections import defaultdict

import matplotlib.pyplot as plt
import plotstyle as st

args = sys.argv[1:]
out = "graphs/probes.png"
if "-o" in args:
    i = args.index("-o")
    out = args[i + 1]
    del args[i:i + 2]
logs = args or sorted(glob.glob("measurements/probes_seed*.log"))
if not logs:
    sys.exit("no probe logs given")

per_seed = []          # one {entries: [probe counts]} per log
nslots = None
for f in logs:
    d = defaultdict(list)
    cur = None
    for line in open(f):
        m = re.match(r"LOAD c=(\d+) n=(\d+)", line)
        if m:
            cur, nslots = int(m.group(1)), int(m.group(2))
            continue
        if line.startswith("ENDLOAD"):
            cur = None
            continue
        m = re.match(r"PROBE n=(\d+) found=0", line)
        if m and cur is not None:
            d[cur].append(int(m.group(1)))
    per_seed.append(d)

loads = sorted(set().union(*[set(d) for d in per_seed]))
mean = {c: sum(sum(d[c]) for d in per_seed if c in d) /
           sum(len(d[c]) for d in per_seed if c in d) for c in loads}
seedmean = {c: [sum(d[c]) / len(d[c]) for d in per_seed if c in d] for c in loads}
alpha = [c / nslots for c in loads]


def theory(a):
    return 0.5 * (1 + 1 / (1 - a) ** 2)


st.setup()
fig, ax = plt.subplots(figsize=(7.4, 4))
ax.vlines(alpha, [min(seedmean[c]) for c in loads],
          [max(seedmean[c]) for c in loads], color=st.BLUE, lw=1.2, alpha=0.5)
ax.plot(alpha, [mean[c] for c in loads], "-o", color=st.BLUE, lw=2, ms=6,
        mec=st.SURFACE, mew=1.5, label=f"measured (mean of {len(logs)} runs)")
grid = [i / 200 for i in range(0, 191)]
ax.plot(grid, [theory(a) for a in grid], "-", color=st.ORANGE, lw=2,
        label="theory: 0.5 (1 + 1/(1-a)^2)")
ax.axhline(nslots, color=st.INK2, lw=1, ls=(0, (4, 3)))
ax.annotate(f"a table of {nslots} slots can never take more than {nslots} probes",
            (0.02, nslots), xytext=(0, -12), textcoords="offset points",
            color=st.INK2, fontsize=8.5)
ax.set_ylim(0, nslots * 1.25)
ax.set_xlim(0, 1)
ax.set_xlabel("load factor a = entries / slots")
ax.set_ylabel("slots examined, absent key")
ax.set_title("Linear probing stays cheap until about 70% full "
             "(bars: min-max over the runs)")
ax.legend(loc="center left", bbox_to_anchor=(0.0, 0.5))
st.save(fig, out)

print("a      measured  theory")
for c, a in zip(loads, alpha):
    print(f"{a:5.2f}  {mean[c]:8.2f}  {theory(a):6.2f}")
