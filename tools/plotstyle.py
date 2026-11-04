"""Shared look for the report graphs (reference palette, light surface).

Colours follow the entity, never the rank: BLUE is always the correct
design / the measured data, ORANGE the comparison (theory, broken build),
AQUA the third series. Slots 1-3 of the reference palette validate for
adjacent and all-pairs use. Aqua is below 3:1 contrast on a light surface,
so every series is also direct-labelled and the numbers are in
measurements/README.md (the table view).
"""
import sys

import matplotlib
matplotlib.use("Agg")  # no display needed; we only write PNG files
import matplotlib.pyplot as plt

BLUE, ORANGE, AQUA = "#2a78d6", "#eb6834", "#1baf7a"
SURFACE, INK, INK2, GRID = "#fcfcfb", "#0b0b0b", "#52514e", "#e3e2de"


def setup():
    plt.rcParams.update({
        "figure.facecolor": SURFACE, "axes.facecolor": SURFACE,
        "savefig.facecolor": SURFACE,
        "text.color": INK, "axes.labelcolor": INK2,
        "xtick.color": INK2, "ytick.color": INK2,
        "axes.edgecolor": GRID, "axes.titlecolor": INK,
        "axes.titlesize": 11, "axes.labelsize": 9.5,
        "xtick.labelsize": 9, "ytick.labelsize": 9,
        "legend.fontsize": 9, "legend.frameon": False,
        "axes.spines.top": False, "axes.spines.right": False,
        "axes.grid": True, "grid.color": GRID, "grid.linewidth": 0.8,
        "axes.axisbelow": True, "font.size": 9.5,
    })


def save(fig, path):
    fig.savefig(path, dpi=200, bbox_inches="tight")
    print("wrote", path, file=sys.stderr)
