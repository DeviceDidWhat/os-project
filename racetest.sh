#!/usr/bin/env bash
# racetest.sh -- same-key race test for effect().
#
# Usage: ./racetest.sh [runs]        (default: 10)
#
# Each run boots a fresh copy of fs.img with several CPUs (-smp 3: the race
# needs real parallelism, which is why crashtest.sh's -smp 1 cannot show it)
# and runs `effecttest race`: four processes call effect() with the SAME key
# at the same time, then the parent prints how many copies of the payload
# ended up in the file. Exactly-once means RACE count=1 in every run.
#
# Race outcomes depend on timing, so the script prints EVERY count, not the
# best one, and the raw console logs go to racelogs/<LOGTAG>/run_<i>.log.
# Run it against each build (see README): lock on; lock off with yields;
# lock off without yields. Rebuild with `make clean && make` in between,
# and set LOGTAG so the logs do not overwrite each other.
#
# Like crashtest.sh this runs QEMU directly, so make can never rebuild
# fs.img behind our back. Run `make fs.img` first.

set -u

RUNS=${1:-10}
LOGTAG=${LOGTAG:-default}
SMP=${SMP:-3}

# ---- tunables (seconds): raise on a slow machine ------------------------
BOOT_WAIT=${BOOT_WAIT:-5}   # from QEMU start until the shell prompt is up
CMD_WAIT=${CMD_WAIT:-5}     # for `effecttest race` to finish

QEMU=${QEMU:-qemu-system-riscv64}
KERNEL=kernel/kernel
IMG=race.img
LOGDIR=racelogs/$LOGTAG

# Same options as QEMUOPTS in the Makefile, with our own image and -smp.
qemuopts() {
  echo -machine virt -bios none -kernel $KERNEL -m 128M -smp "$SMP" -nographic \
    -global virtio-mmio.force-legacy=false \
    -drive file="$1",if=none,format=raw,id=x0 \
    -device virtio-blk-device,drive=x0,bus=virtio-mmio-bus.0
}

# boot <img> <secs> <command>: type the command into the console, kill QEMU
# after <secs> seconds, strip \r.
boot() {
  local img=$1 secs=$2 cmd=$3
  { sleep "$BOOT_WAIT"; printf '%s\n' "$cmd"; sleep "$CMD_WAIT"; } |
    timeout -s KILL "$secs" "$QEMU" $(qemuopts "$img") 2>&1 | tr -d '\r'
}

for f in fs.img $KERNEL user/_effecttest; do
  [ -e "$f" ] || { echo "$0: $f missing; run 'make fs.img' first" >&2; exit 2; }
done
command -v "$QEMU" >/dev/null || { echo "$0: $QEMU not found" >&2; exit 2; }
mkdir -p "$LOGDIR"
rm -f "$LOGDIR"/run_*.log

echo "racetest: $RUNS runs, -smp $SMP, logs in $LOGDIR"
printf '%-5s %s\n' run count
counts=""
bad=0
for i in $(seq 1 "$RUNS"); do
  cp fs.img $IMG                                    # fresh image every run
  log=$LOGDIR/run_$i.log
  boot $IMG $((BOOT_WAIT + CMD_WAIT + 3)) "effecttest race" > "$log"
  c=$(sed -n 's/^RACE count=\([0-9-]*\).*/\1/p' "$log" | head -1)
  if [ -z "$c" ]; then
    c="?"; bad=$((bad + 1))                         # no RACE line: see the log
  fi
  counts="$counts $c"
  printf '%-5s %s\n' "$i" "$c"
done
rm -f $IMG

echo "counts:$counts"
# Tally, e.g. "count=1 x8, count=3 x2". A "?" means the run produced no
# RACE line (QEMU timed out or crashed); look at that run's log.
echo "summary: $RUNS runs ->$(echo "$counts" | tr ' ' '\n' | grep -v '^$' | sort | uniq -c |
  awk '{printf " count=%s x%s,", $2, $1}' | sed 's/,$//')"
[ "$bad" = 0 ]
