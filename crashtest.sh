#!/usr/bin/env bash
# crashtest.sh -- crash-consistency harness for effect().
#
# Usage: ./crashtest.sh [append|create|recovery]      (default: append)
#
# append / create: for every crash point N = 1..MAXN this script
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
# so every crash point has been covered.
#
# recovery: a three-boot run that crashes DURING log recovery (limitation
# #10 in the guide). Boot 1 crashes at tick RECOVERY_TICK (12: committed,
# partly installed). Boot 2 runs a kernel built with RECOVERY_CRASH_AT=N
# ($RECOVERY_KERNEL), which panics before the Nth recovery write. Boot 3 is
# the normal kernel again: it must recover a second time and the replay
# must still show the payload exactly once. Build the second kernel with
#   make clean && make RECOVERY_CRASH_AT=2 kernel/kernel \
#     && cp kernel/kernel kernel/kernel.reccrash && make clean && make
#
# Raw console logs are kept in crashlogs/<mode>[_<LOGTAG>]/; they are the
# evidence for the report and are meant to be committed. Set LOGTAG when
# running a deliberately broken build (e.g. LOGTAG=split) so its logs do
# not overwrite the real ones.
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
  append | recovery) EXTRA="" ;;
  create) EXTRA=" create" ;;
  *) echo "usage: $0 [append|create|recovery]" >&2; exit 2 ;;
esac

# ---- tunables (seconds) -------------------------------------------------
# These are the only fixed waits. Raise them on a slow machine; or set
# USE_EXPECT=1 to wait for the "$ " shell prompt instead of sleeping
# (needs the `expect` program).
BOOT_WAIT=${BOOT_WAIT:-5}   # from QEMU start until the shell prompt is up
CMD_WAIT=${CMD_WAIT:-4}     # for one command to finish
MAXN=${MAXN:-60}            # highest crash point tried
USE_EXPECT=${USE_EXPECT:-0}
LOGTAG=${LOGTAG:-}          # suffix for the log directory (broken builds)

# recovery mode only
RECOVERY_TICK=${RECOVERY_TICK:-12}                      # committed, partly installed
RECOVERY_KERNEL=${RECOVERY_KERNEL:-kernel/kernel.reccrash} # built with RECOVERY_CRASH_AT=N

QEMU=${QEMU:-qemu-system-riscv64}
KERNEL=kernel/kernel
IMG=run.img
LOGDIR=crashlogs/$OP${LOGTAG:+_$LOGTAG}

# Same options as QEMUOPTS in the Makefile, but -smp 1 and our own image.
# CT_KERNEL, when set, replaces the kernel for one boot (recovery mode).
qemuopts() {
  echo -machine virt -bios none -kernel "${CT_KERNEL:-$KERNEL}" -m 128M -smp 1 -nographic \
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
rm -f "$LOGDIR"/boot[123]_*.log "$LOGDIR"/boot[123].log

PER_BOOT=$((BOOT_WAIT + CMD_WAIT + 3))   # timeout for a one-command boot

# ---- recovery mode: crash, crash again during recovery, recover ------------
if [ "$OP" = recovery ]; then
  if [ ! -e "$RECOVERY_KERNEL" ]; then
    echo "$0: $RECOVERY_KERNEL missing. Build it with:" >&2
    echo "  make clean && make RECOVERY_CRASH_AT=2 kernel/kernel && cp kernel/kernel $RECOVERY_KERNEL && make clean && make" >&2
    exit 2
  fi
  l1=$LOGDIR/boot1.log; l2=$LOGDIR/boot2.log; l3=$LOGDIR/boot3.log
  cp fs.img $IMG
  boot $IMG $PER_BOOT "effecttest crash $RECOVERY_TICK" > "$l1"       # 1. crash mid-install
  where=$(grep -o "tick $RECOVERY_TICK = .*" "$l1" | head -1)
  CT_KERNEL=$RECOVERY_KERNEL boot $IMG $PER_BOOT > "$l2"              # 2. crash during recovery
  boot $IMG $PER_BOOT "effecttest replay" > "$l3"                     # 3. recover again, replay
  rm -f $IMG

  rec2=$(grep -c "recovering tail" "$l2"); rec3=$(grep -c "recovering tail" "$l3")
  crash2=$(grep -o "recovery crash: before recovery write [0-9]*" "$l2" | head -1)
  replay=$(grep -o "REPLAY .*" "$l3" | head -1)
  printf '%-6s %-45s %s\n' boot event "recovery lines"
  printf '%-6s %-45s %s\n' 1 "${where:-(no tick line in $l1)}" -
  printf '%-6s %-45s %s\n' 2 "${crash2:-(no recovery crash in $l2)}" "$rec2"
  printf '%-6s %-45s %s\n' 3 "${replay:-(no REPLAY line in $l3)}" "$rec3"
  if [ -n "$where" ] && [ -n "$crash2" ] && [ "$rec2" -gt 0 ] && [ "$rec3" -gt 0 ] \
     && echo "$replay" | grep -q "count=1$"; then
    echo "recovery-crash PASS: recovery ran on boot 2 and again on boot 3, payload present once"
    exit 0
  fi
  echo "recovery-crash FAIL"
  exit 1
fi

# ---- crash-point loop -------------------------------------------------------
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
echo "$pass/$total crash points PASS ($OP${LOGTAG:+, $LOGTAG})"
[ "$pass" = "$total" ] && [ "$covered" = 1 ]
