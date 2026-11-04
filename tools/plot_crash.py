#!/usr/bin/env python3
"""Crash point vs copies of the payload after crash + reboot + replay.

usage: tools/plot_crash.py [good_dir] [broken_dir] [graphs/crash_points.png]
       (defaults: crashlogs/append  crashlogs/append_split)

Reads "REPLAY r=.. count=K" from every boot2_N.log. Exactly once means K = 1.
Top: the real design (one transaction). Bottom: the deliberately broken
build (end_op; begin_op; between the file change and the key record).
"""
import glob
import os
import re
import sys

import matplotlib.pyplot as plt
import plotstyle as st

good = sys.argv[1] if len(sys.argv) > 1 else "crashlogs/append"
bad = sys.argv[2] if len(sys.argv) > 2 else "crashlogs/append_split"
out = sys.argv[3] if len(sys.argv) > 3 else "graphs/crash_points.png"


def counts(d):
    """{crash point N: copies of the payload after replay}"""
    res = {}
    for f in glob.glob(os.path.join(d, "boot2_*.log")):
        n = int(re.search(r"boot2_(\d+)\.log", f).group(1))
        m = re.search(r"REPLAY r=-?\d+ count=(\d+)", open(f).read())
        if m:
            res[n] = int(m.group(1))
    return dict(sorted(res.items()))


series = ((good, counts(good), st.BLUE, "one transaction (correct)"),
          (bad, counts(bad), st.ORANGE, "split transaction (broken control)"))
for d, c, _, _ in series:
    if not c:
        sys.exit("no REPLAY lines in " + d)

st.setup()
top = max(max(c.values()) for _, c, _, _ in series)
fig, axes = plt.subplots(2, 1, figsize=(8.5, 5.6), sharey=True)
fig.subplots_adjust(hspace=0.55)
for ax, (d, c, color, name) in zip(axes, series):
    ks = list(c)
    ax.bar(ks, [c[k] for k in ks], color=color, width=0.62, label=name)
    ax.tick_params(labelbottom=True)
    ax.axhline(1, color=st.INK2, lw=1, ls=(0, (4, 3)))
    bad_pts = [k for k in ks if c[k] != 1]
    npass = len(ks) - len(bad_pts)
    ax.set_title(f"{name}: {npass}/{len(ks)} crash points give exactly one copy",
                 loc="left")
    ax.set_ylim(0, top + 1.0)
    ax.set_yticks(range(0, top + 1))
    ax.set_ylabel("copies in file")
    ax.set_xticks(ks)
    ax.grid(axis="x", visible=False)
    if bad_pts:
        ax.annotate(f"fails at points {min(bad_pts)}-{max(bad_pts)}: the append is "
                    "committed but its key record is not",
                    (sum(bad_pts) / len(bad_pts), top + 0.35), xytext=(0, 0),
                    textcoords="offset points", ha="center", color=st.INK2,
                    fontsize=9)
for ax in axes:
    ax.text(0.995, 1.06, "exactly once = 1 copy", transform=ax.get_yaxis_transform(),
            ha="right", va="bottom", color=st.INK2, fontsize=8.5)
axes[1].set_xlabel("crash point N (power cut just before tick N)")
fig.legend(handles=[plt.Rectangle((0, 0), 1, 1, color=c) for _, _, c, _ in series],
           labels=[n for _, _, _, n in series], loc="lower center", ncol=2,
           bbox_to_anchor=(0.5, -0.04))
st.save(fig, out)
