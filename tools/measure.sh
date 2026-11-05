#!/usr/bin/env bash
# measure.sh -- collect the raw QEMU logs the report's graphs are made from.
#
# Usage (repo root, after `make fs.img`):
#   tools/measure.sh [cost|timing|probes|usertests|all|tests]   (default: all)
#
#   cost       effecttest cost       -> measurements/cost.log
#   timing     effecttest timing     -> measurements/timing.log
#   probes     effecttest probes S   -> measurements/probes_seed<S>.log, S=1..SEEDS
#                                       (needs kernel/kernel.probe, see below)
#   usertests  usertests -q          -> measurements/usertests.log
#   tests      the functional tests  -> testlogs/<name>.log: effecttest bigkey,
#              conflict, full, create, edges, nospace (one CPU) and mix (-smp 3,
#              it needs real parallelism). Not part of `all`.
#
# Every measurement boots a FRESH copy of fs.img with -smp 1: one CPU, so the
# disk-write counts are exact (with several CPUs, group commit can merge
# transactions and push the per-effect cost below 2; that is a separate
# result, not a measurement error). QEMU is run directly, never through make,
# so make cannot rebuild fs.img underneath us. Each run ends as soon as its
# marker line appears in the log, or after MAXWAIT seconds.
#
# The probe count needs a kernel whose effect_lookup prints PROBE lines. Build
# it once (this does a make clean before and after):
#   tools/measure.sh buildprobe
# which runs: make clean && make EFFECT_PROBE_LOG=1 kernel/kernel
#   && cp kernel/kernel kernel/kernel.probe && make clean && make fs.img kernel/kernel
set -u
cd "$(dirname "$0")/.."

WHAT=${1:-all}
SEEDS=${SEEDS:-5}
BOOT_WAIT=${BOOT_WAIT:-4}      # seconds from QEMU start until the shell prompt
QEMU=${QEMU:-qemu-system-riscv64}
OUT=measurements
mkdir -p "$OUT"

# run <kernel> <logfile> <marker-regex> <max-seconds> <command> [cpus]
run() {
  local kernel=$1 log=$2 marker=$3 max=$4 cmd=$5 smp=${6:-1}
  local img="measure_$$.img" waited=0
  cp fs.img "$img"
  {
    { sleep "$BOOT_WAIT"; printf '%s\n' "$cmd"; sleep "$max"; } |
      timeout -s KILL $((BOOT_WAIT + max + 5)) "$QEMU" \
        -machine virt -bios none -kernel "$kernel" -m 128M -smp "$smp" -nographic \
        -global virtio-mmio.force-legacy=false \
        -drive file="$img",if=none,format=raw,id=x0 \
        -device virtio-blk-device,drive=x0,bus=virtio-mmio-bus.0 2>&1 |
      sed -u 's/\r//g' > "$log"
  } &
  local bg=$!
  while [ "$waited" -lt $((BOOT_WAIT + max)) ]; do
    grep -Eq "$marker" "$log" 2>/dev/null && break
    sleep 1; waited=$((waited + 1))
  done
  sleep 1                                   # let the last lines reach the log
  pkill -KILL -f "file=$img" 2>/dev/null
  wait "$bg" 2>/dev/null
  rm -f "$img"
  if grep -Eq "$marker" "$log"; then echo "ok   $log"; else echo "FAIL $log (marker '$marker' not seen)"; return 1; fi
}

buildprobe() {
  make clean >/dev/null && make EFFECT_PROBE_LOG=1 kernel/kernel >/dev/null &&
    cp kernel/kernel kernel/kernel.probe &&
    make clean >/dev/null && make fs.img kernel/kernel >/dev/null &&
    echo "built kernel/kernel.probe"
}

for f in fs.img kernel/kernel user/_effecttest; do
  [ -e "$f" ] || { echo "$0: $f missing; run 'make fs.img' first" >&2; exit 2; }
done
command -v "$QEMU" >/dev/null || { echo "$0: $QEMU not found" >&2; exit 2; }

rc=0
case "$WHAT" in
  buildprobe) buildprobe; exit $? ;;
esac
case "$WHAT" in cost | all)
  run kernel/kernel $OUT/cost.log 'COSTSPAN' 30 "effecttest cost" || rc=1 ;; esac
case "$WHAT" in timing | all)
  run kernel/kernel $OUT/timing.log 'TIME ops' 60 "effecttest timing" || rc=1 ;; esac
case "$WHAT" in probes | all)
  if [ ! -e kernel/kernel.probe ]; then
    echo "kernel/kernel.probe missing: run 'tools/measure.sh buildprobe' first" >&2; rc=1
  else
    for s in $(seq 1 "$SEEDS"); do
      run kernel/kernel.probe $OUT/probes_seed$s.log 'PROBES (done|unexpected)' 120 \
        "effecttest probes $s" || rc=1
    done
  fi ;; esac
case "$WHAT" in tests)
  mkdir -p testlogs
  run kernel/kernel testlogs/bigkey.log   '^BIGKEY '           30 "effecttest bigkey"   || rc=1
  run kernel/kernel testlogs/conflict.log '^CONFLICT '         30 "effecttest conflict" || rc=1
  run kernel/kernel testlogs/full.log     '^FULL '             30 "effecttest full"     || rc=1
  run kernel/kernel testlogs/create.log   '^CREATE '           30 "effecttest create"   || rc=1
  run kernel/kernel testlogs/edges.log    '^EDGES op-changed=' 30 "effecttest edges"    || rc=1
  run kernel/kernel testlogs/nospace.log  '^NOSPACE '         240 "effecttest nospace"  || rc=1
  run kernel/kernel testlogs/mix.log      '^MIX '              60 "effecttest mix" 3    || rc=1 ;; esac
case "$WHAT" in usertests | all)
  run kernel/kernel $OUT/usertests.log 'ALL TESTS PASSED|SOME TESTS FAILED' 900 \
    "usertests -q" || rc=1 ;; esac
exit $rc
