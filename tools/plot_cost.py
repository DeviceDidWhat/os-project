#!/usr/bin/env python3
"""Disk writes per call: write() vs effect() vs replay, from a raw QEMU log.

usage: tools/plot_cost.py [measurements/cost.log] [graphs/cost.png]

Reads the "COST n=.. plain=.. effect=.. replay=.." lines that
`effecttest cost` printed. Nothing is typed in by hand.
Theory: a commit that dirties k blocks makes W(k) = 2k + 2 disk writes
(k log copies + commit header + k home copies + clearing header).
"""
import re
import sys

import matplotlib.pyplot as plt
import plotstyle as st

log = sys.argv[1] if len(sys.argv) > 1 else "measurements/cost.log"
out = sys.argv[2] if len(sys.argv) > 2 else "graphs/cost.png"

rows = [tuple(map(int, m.groups())) for m in re.finditer(
    r"^COST n=(\d+) plain=(\d+) effect=(\d+) replay=(\d+)",
    open(log).read(), re.M)]
if not rows:
    sys.exit("no COST lines in " + log)

n = [r[0] for r in rows]
plain, eff, rep = ([r[i] for r in rows] for i in (1, 2, 3))
x = list(range(len(n)))

st.setup()
fig, (a, b) = plt.subplots(1, 2, figsize=(9, 3.6),
                           gridspec_kw={"width_ratios": [1.5, 1]})

for ys, color, name in ((eff, st.ORANGE, "effect()"),
                        (plain, st.BLUE, "write()"),
                        (rep, st.AQUA, "effect() replay")):
    a.plot(x, ys, "-o", color=color, lw=2, ms=6, mec=st.SURFACE, mew=1.5,
           label=name)
    a.annotate(f"{name}  {ys[-1]}", (x[-1], ys[-1]), xytext=(8, 0),
               textcoords="offset points", va="center", color=st.INK2,
               fontsize=9)
a.set_xticks(x, [str(v) for v in n])
a.set_xlim(-0.3, len(x) - 1 + 1.9)
a.set_ylim(-0.7, 12)
a.set_xlabel("payload size (bytes)")
a.set_ylabel("disk writes per call")
a.set_title("Each call allocates one block: k = 3 (write) and k = 4 (effect)")
a.legend(loc="center left", bbox_to_anchor=(0.0, 0.45))

extra = [e - p for e, p in zip(eff, plain)]
bars = b.bar(x, extra, color=st.BLUE, width=0.55)
for r, v in zip(bars, extra):
    b.annotate(str(v), (r.get_x() + r.get_width() / 2, v), xytext=(0, 3),
               textcoords="offset points", ha="center", color=st.INK2)
b.set_xticks(x, [str(v) for v in n])
b.set_ylim(0, 4)
b.set_xlabel("payload size (bytes)")
b.set_ylabel("extra writes = effect() - write()")
b.set_title("Extra cost: W(k+1) - W(k) = 2")
b.grid(axis="x", visible=False)

st.save(fig, out)
