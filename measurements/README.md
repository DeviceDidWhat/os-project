# Measurements: measured numbers next to the theory

Everything here comes from raw QEMU logs in this folder, collected by
`tools/measure.sh` (one CPU, `-smp 1`, a fresh `fs.img` per run). The graphs in
`../graphs/` are drawn from those logs (and from `../crashlogs/`) by
`tools/make_graphs.sh`; no number is typed in by hand. To redo everything:

```
make fs.img
tools/measure.sh buildprobe     # once: builds kernel/kernel.probe (EFFECT_PROBE_LOG=1)
tools/measure.sh all            # cost, timing, 5 probe seeds, usertests -q
tools/make_graphs.sh
```

## 1. Disk writes per call — `cost.log`, `graphs/cost.png`

**Theory.** `commit()` of a transaction that dirties *k* distinct blocks makes
*k* log copies + 1 commit header + *k* home copies + 1 clearing header:

    W(k) = 2k + 2          extra cost of an effect = W(k+1) - W(k) = 2

A replay of a known key dirties nothing, so `commit()` sees an empty log and
writes 0 blocks (only reads, served by the buffer cache).

**Measured** (`effecttest cost`; the counter is the kernel's `diskwrites`,
read through `crashat(0)`). Each call goes to a fresh empty file, so it
allocates one data block: *k* = 3 for `write()` (bitmap, data, inode) and
*k* = 4 for `effect()` (the same plus the effect-table block).

| payload bytes | `write()` | `effect()` | replay |
|---:|---:|---:|---:|
| 1 | 8 | 10 | 0 |
| 64 | 8 | 10 | 0 |
| 256 | 8 | 10 | 0 |
| 512 | 8 | 10 | 0 |
| 1024 | 8 | 10 | 0 |

Theory W(3) = 8, W(4) = 10, replay 0: **exact match**, flat in the payload size
(a payload up to 1024 bytes written at offset 0 stays in one block).

Two more runs check the formula for other *k* (same log):

| case | `write()` k → W | `effect()` k → W | extra |
|---|---|---|---|
| 1 byte into a block that already exists (`COSTEXIST`) | 2 → **6** | 3 → **8** | 2 |
| 1024 bytes starting mid-block, spans 2 blocks and allocates one (`COSTSPAN`) | 4 → **10** | 5 → **12** | 2 |

The extra cost is **2 writes in every case** (one log copy and one home copy of
the table block), as W(k+1) - W(k) predicts. Note the earlier hand test that
showed 8 for an effect was an append into an existing block (k = 3), not a
fresh one.

*With several CPUs* (group commit) two effects committed together share the
table block once (absorption), so the per-effect extra can drop below 2. The
numbers above are `-smp 1` on purpose, so each call has its own commit; the
group-commit saving is a different result and was not measured.

## 2. Slots examined vs load — `probes_seed1..5.log`, `graphs/probes.png`

**Theory** (Knuth, linear probing, unsuccessful search, load factor
α = entries / slots):

    probes(absent key) ≈ ½ (1 + 1 / (1-α)²)

**Method.** The kernel built with `EFFECT_PROBE_LOG=1` prints
`PROBE n=<slots examined> found=<..>` for every lookup. `effecttest probes S`
inserts pseudo-random keys and, every 4 entries, looks up 100 keys that are
not in the table. Those lookups are APPENDs to a missing file: the lookup runs,
the work fails, and a failure is not recorded, so the table is not changed by
the measuring. Only the `PROBE` lines between `LOAD` and `ENDLOAD` are used.
5 runs (seeds 1-5), 500 lookups per load level, table of 64 slots
(`EFFECT_NBLOCKS 1`).

| α | measured | theory |
|---:|---:|---:|
| 0.00 | 1.00 | 1.00 |
| 0.06 | 1.09 | 1.07 |
| 0.12 | 1.12 | 1.15 |
| 0.19 | 1.28 | 1.26 |
| 0.25 | 1.47 | 1.39 |
| 0.31 | 1.68 | 1.56 |
| 0.38 | 1.96 | 1.78 |
| 0.44 | 2.16 | 2.08 |
| 0.50 | 2.54 | 2.50 |
| 0.56 | 3.59 | 3.11 |
| 0.62 | 4.08 | 4.06 |
| 0.69 | 5.83 | 5.62 |
| 0.75 | 8.59 | 8.50 |
| 0.81 | 11.11 | 14.72 |
| 0.88 | 15.42 | 32.50 |
| 0.94 | 22.37 | 128.50 |

**Reading it.** Up to α = 0.75 the measurement follows the formula (within
about 10% at every level except α = 0.56, where it is 15%; the bars in the
graph show the spread between the 5 runs). Probes stay near 1-3 up to half
full and then grow quickly, which is why the table should not be run close to
full. Above α ≈ 0.8 the measurement falls **below** the theory. That is expected
and not an error: the formula is the limit for a very large table, but ours has
only 64 slots, so a search can never exceed 64 probes (theory at α = 0.94 says
128), and the average over a finite table is smaller. The slot hash is also not
a random function, which adds a little spread at mid loads. Probe counts affect
speed only: every probe is a buffer-cache lookup, never a disk write.

## 3. Time per call — `timing.log` (coarse, optional)

`effecttest timing`: 50 one-byte `write()` calls, 50 `effect()` calls with
distinct keys, and 5000 replays (100 passes over the same 50 keys), timed with
`uptime()`.

    TIME ops=50 plain=2 effect=3 replay=10   (ticks)

One tick is a timer interrupt, so this is a **coarse** measurement: repeated
runs (two machines) gave `plain` 1-4, `effect` 3-7, `replay` 10-12 ticks,
depending on what else the host was doing. What it supports: an effect costs a
little more than a plain write (two extra disk writes each), and a replay is
far cheaper than either (5000 replays took two to three times as long as 50
effects, i.e. roughly 30 to 50 times less per call), because it writes
nothing. It
does not support a precise ratio. Use the disk-write counts above for exact
comparisons.

## 4. Regression — `usertests.log`

`usertests -q` on the final kernel (hand-in knob values, probe logging off):

`ALL TESTS PASSED` (61 tests, each `OK`): the effect project's changes to
`log.c`, `fs.c`, `mkfs.c` and the syscall table broke nothing else.

## 5. Crash points, correct vs broken — `graphs/crash_points.png`

Drawn from `../crashlogs/append/` and `../crashlogs/append_split/` (the "copies
of the payload after crash, reboot and replay" in each `boot2_N.log`): the real
design gives exactly one copy at all 16 points; the split-transaction control
gives two copies at points 9-15 and passes 11 of 18.

## 6. Functional tests — `../testlogs/`

`tools/measure.sh tests` boots a fresh copy of `fs.img` for each test and keeps
the raw console log in `../testlogs/<name>.log` (one CPU; `mix` uses `-smp 3`):

    BIGKEY a=1 b=1 count=2
    CONFLICT first=3 second=-3 A=1 B=0
    FULL after 64 entries: r=-2 size 64->64 replay=1
    CREATE first=0 replay=0 newkey-same-name=-1
    EDGES ... fail-then-succeed=-1,1 count=1 / op-changed=-3
    NOSPACE filled=860 full=-1 retry=1 replay=1 count=1
    MIX size=36 expected=36 noise=20480 expected=20480 replays_ok=1 size_after=36

`nospace` fills the disk (860 one-block writes on this image), so an APPEND
cannot get a block: it must fail without being recorded, and the same key must
succeed once a file is deleted. `mix` runs effects from three processes while
a fourth does 40 ordinary 512-byte writes through the same log.

## Limits of these measurements

- Disk-write counts are exact; the timing is coarse (tick resolution).
- The probe run uses one table size (64 slots). A larger `EFFECT_NBLOCKS` (after
  `make clean`) would follow the formula to a higher α, because the finite-size
  cap moves out.
- Counts are for `-smp 1`. Group commit with several CPUs can lower the
  per-effect extra cost below 2; that was not measured.
