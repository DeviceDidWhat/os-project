#!/usr/bin/env bash
# crashtest.sh -- crash-consistency harness for effect().
#
# Usage: ./crashtest.sh [append|create]      (default: append)
#
# For every crash point N = 1..MAXN this script
#   1. copies the pristine fs.img to run.img,
#   2. boot 1: runs `effecttest crash N [create]`, which arms a kernel panic
#      at the N-th log "tick" and then performs the effect. The panic is the
#      simulated power cut: xv6 spins forever after a panic, so `timeout`
#      kills QEMU and the disk is left exactly as it was at that instant,
#   3. boot 2: reboots on the SAME run.img and runs `effecttest replay`,
#      which calls effect() again with the same key and reports what is on
#      disk (APPEND: how many copies of the payload; CREATE: does the file
#      exist and what did effect() return),
#   4. judges the result: exactly once means APPEND count=1, CREATE r=0 exists=1.
# It stops early when boot 1 prints NOCRASH, i.e. N is past the last tick,
# so every crash point has been covered. Raw console logs are kept in
# crashlogs/<op>/boot{1,2}_N.log; they are the evidence for the report and
# are meant to be committed.
#
# QEMU is run directly, never through `make`: a `make qemu` would be free to
# rebuild fs.img (and user programs) between boot 1 and boot 2, which would
# silently replace the crashed disk with a fresh one and make every point
# "pass". Run `make fs.img` once, before this script, and leave it alone.
# -smp 1 keeps the tick numbering deterministic (no other hart can slip a
# log transaction into the armed window).

set -u

OP=${1:-append}
case "$OP" in
  append) EXTRA="" ;;
  create) EXTRA=" create" ;;
  *) echo "usage: $0 [append|create]" >&2; exit 2 ;;
esac

# ---- tunables (seconds) -------------------------------------------------
# These are the only fixed waits. Raise them on a slow machine; or set
# USE_EXPECT=1 to wait for the "$ " shell prompt instead of sleeping
# (needs the `expect` program).
BOOT_WAIT=${BOOT_WAIT:-5}   # from QEMU start until the shell prompt is up
CMD_WAIT=${CMD_WAIT:-4}     # for one command to finish
MAXN=${MAXN:-60}            # highest crash point tried
USE_EXPECT=${USE_EXPECT:-0}

QEMU=${QEMU:-qemu-system-riscv64}
KERNEL=kernel/kernel
IMG=run.img
LOGDIR=crashlogs/$OP

# Same options as QEMUOPTS in the Makefile, but -smp 1 and our own image.
qemuopts() {
  echo -machine virt -bios none -kernel $KERNEL -m 128M -smp 1 -nographic \
    -global virtio-mmio.force-legacy=false \
    -drive file="$1",if=none,format=raw,id=x0 \
    -device virtio-blk-device,drive=x0,bus=virtio-mmio-bus.0
}

# boot <img> <secs> <commands...>
# Boots xv6 on <img>, types each command into the console, and kills QEMU
# after <secs> seconds (the power cut). Output goes to stdout with \r removed.
boot() {
  local img=$1 secs=$2; shift 2
  if [ "$USE_EXPECT" = 1 ] && command -v expect >/dev/null; then
    # Prompt-driven: send each command only once the "$ " prompt has been
    # seen, then wait up to <secs> for the next prompt. After a panic no
    # prompt ever comes, so that wait is the power cut. The QEMU command
    # line and the command list (one per line) travel in the environment,
    # because `expect -c` leaves no room for argv. QEMU is killed by pid:
    # closing the pty is not enough for a native Windows QEMU under MSYS2.
    CT_CMDS=$(printf '%s\n' "$@") CT_QEMU="$QEMU $(qemuopts "$img")" CT_SECS=$secs \
    timeout -s KILL $((secs * ($# + 2))) expect -c '
      set timeout $::env(CT_SECS)
      spawn {*}$::env(CT_QEMU)
      foreach c [split $::env(CT_CMDS) "\n"] {
        expect "$ " {} timeout { break } eof { break }
        send "$c\r"
      }
      expect "$ " {} timeout {} eof {}
      catch {exec kill -9 [exp_pid]}
      catch {close}
      catch {wait}
    ' 2>&1 | tr -d '\r'
  else
    {
      sleep "$BOOT_WAIT"
      local c
      for c in "$@"; do
        printf '%s\n' "$c"
        sleep "$CMD_WAIT"
      done
    } | timeout -s KILL "$secs" "$QEMU" $(qemuopts "$img") 2>&1 | tr -d '\r'
  fi
}

# ---- preflight ------------------------------------------------------------
for f in fs.img $KERNEL user/_effecttest; do
  [ -e "$f" ] || { echo "$0: $f missing; run 'make fs.img' first" >&2; exit 2; }
done
command -v "$QEMU" >/dev/null || { echo "$0: $QEMU not found" >&2; exit 2; }
mkdir -p "$LOGDIR"
rm -f "$LOGDIR"/boot[12]_*.log

PER_BOOT=$((BOOT_WAIT + CMD_WAIT + 3))   # timeout for a one-command boot

printf '%-5s %-45s %-8s %-8s %s\n' point "crashed at" replay recovery result
total=0 pass=0 covered=0

for N in $(seq 1 "$MAXN"); do
  cp fs.img $IMG                                   # 1. fresh pristine copy
  l1=$LOGDIR/boot1_$N.log
  l2=$LOGDIR/boot2_$N.log

  boot $IMG $PER_BOOT "effecttest crash $N$EXTRA" > "$l1"      # 2. boot 1

  if grep -q NOCRASH "$l1"; then                               # 3. past the last tick
    covered=1
    echo "N=$N: NOCRASH -- every crash point (1..$((N-1))) is covered"
    break
  fi

  where=$(grep -o "tick $N = .*" "$l1" | head -1)             # 4. where it died
  if [ -z "$where" ]; then
    # Neither a panic nor NOCRASH: the command never ran or QEMU timed out
    # before it finished. Usually a BOOT_WAIT/CMD_WAIT problem, not a bug.
    printf '%-5s %-45s %-8s %-8s %s\n' "$N" "(no tick line in $l1)" - - FAIL
    total=$((total + 1))
    continue
  fi
  where=${where#tick $N = }

  boot $IMG $PER_BOOT "effecttest replay$EXTRA" > "$l2"       # 5. boot 2, same disk

  replay=$(grep -o "REPLAY .*" "$l2" | head -1)
  r=$(echo "$replay" | sed -n 's/.*r=\(-\{0,1\}[0-9]*\).*/\1/p')
  nrec=$(grep -c "recovering tail" "$l2")
  if [ "$nrec" -gt 0 ]; then rec="yes($nrec)"; else rec=no; fi

  case "$OP" in                                                # 6. judge
    append) echo "$replay" | grep -q "count=1$" && verdict=PASS || verdict=FAIL ;;
    create) echo "$replay" | grep -q "r=0 exists=1$" && verdict=PASS || verdict=FAIL ;;
  esac
  [ -z "$replay" ] && verdict=FAIL

  total=$((total + 1))
  [ "$verdict" = PASS ] && pass=$((pass + 1))
  printf '%-5s %-45s %-8s %-8s %s\n' "$N" "$where" "${r:--}" "$rec" "$verdict"   # 7. row
done

rm -f $IMG
if [ "$covered" = 0 ]; then
  echo "warning: reached MAXN=$MAXN without seeing NOCRASH; raise MAXN" >&2
fi
echo "$pass/$total crash points PASS ($OP)"
[ "$pass" = "$total" ] && [ "$covered" = 1 ]
