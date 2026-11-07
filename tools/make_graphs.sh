#!/usr/bin/env bash
# make_graphs.sh -- regenerate every graph from the raw logs. Run from the
# repo root:  tools/make_graphs.sh
# Every number in a graph is parsed from a log; nothing is typed in by hand.
#   graphs/cost.png          measurements/cost.log
#   graphs/crash_points.png  crashlogs/append, crashlogs/append_split
#   graphs/probes.png        measurements/probes_seed*.log   (if present)
# It also writes the per-crash-point table, crashlogs/crash_table.md.
set -eu
cd "$(dirname "$0")/.."
mkdir -p graphs
python3 tools/plot_cost.py
python3 tools/plot_crash.py
python3 tools/crash_table.py > crashlogs/crash_table.md
if ls measurements/probes_seed*.log >/dev/null 2>&1; then
  python3 tools/plot_probes.py > measurements/probes_table.txt
  cat measurements/probes_table.txt
else
  echo "no measurements/probes_seed*.log: run tools/measure.sh probes first" >&2
fi
