# Exactly-Once Filesystem Effects

## Problem and idea

A client may retry a filesystem request after a crash because it cannot know
whether the original reply reached it. A plain retry can append the same bytes
twice. This project adds `effect(key, op, path, buf, n)`: the key identifies a
request, and the filesystem change plus the key's result are committed in one
xv6 log transaction. A retry finds the key and returns the saved result without
changing the file.

## Design

The on-disk effect table is reserved by `mkfs` after the bitmap. With the
hand-in parameters it starts at block **47** and has one 1024-byte block,
holding 64 entries of 16 bytes. A table entry stores a 64-bit key, the integer
result, and a 32-bit FNV-1a request fingerprint. Linear probing handles
collisions. A global sleep-lock serializes lookup, the filesystem operation,
and insertion.

`sys_effect` validates arguments and copies the payload into kernel memory
before `begin_op()`. `do_append` and `do_create` then modify the file without
opening another transaction. The operation and `effect_insert` are followed by
one `end_op()`. Failed operations are not recorded with the hand-in policy,
so a later valid request can retry them.

## Why it is correct

Let **B** mean that neither the file change nor its key record is durable, and
let **A** mean that the file change and its matching key record are durable.
The transaction log provides the single atomic transition B -> A: the commit
header is written only after all log copies, and recovery installs the
committed log before clearing it. A retry in A reads the matching fingerprint
and returns the stored result; it performs no file write. A retry in B repeats
the operation once.

The append logs contain 16 crash ticks. A crash is injected immediately before
the named tick:

| Region | Real ticks and event | State after reboot | Reason |
|---|---:|---|---|
| R1 | 1-5, `log_write` | B | Dirty buffers exist only in memory. |
| R2 | 6-9, `write_log` | B | Log copies exist, but no commit header exists. |
| R3 | 10, before COMMIT header | B | The transaction has not crossed its atomic point. |
| R4 | 11-14, home writes | A after recovery | The commit header exists; recovery re-installs all log blocks. |
| R5 | 15, CLEAR header; 16, after `end_op` | A | Home writes and the key record are complete; clearing or losing the reply cannot undo them. |

Thus ticks 1-10 replay the request, while ticks 11-16 replay the saved result
and do not append again. Tick 17 produced `NOCRASH`, confirming the final tick.
The create run has the same 1-16 structure and replays `r=0, exists=1`.
Recovery was also tested separately: a crash at recovery tick 2 was followed
by another boot and still produced `REPLAY r=6 count=1`.

## Results

The crash harness recorded one copy at every normal append crash point
1-16, and `REPLAY r=6 count=1`. The deliberately broken split-transaction
build produced two copies at points 9-15, demonstrating why one transaction is
necessary. The table tests gave `BIGKEY a=1 b=1 count=2`,
`CONFLICT first=3 second=-3 A=1 B=0`, `FULL ... r=-2 ... replay=1`, and
`CREATE first=0 replay=0 newkey-same-name=-1`. `usertests -q` reported all
tests passed.

## Cost

If a transaction dirties `k` distinct blocks, xv6 writes `k` log copies, one
commit header, `k` home copies, and one clearing header:

`W(k) = 2k + 2`.

An ordinary fresh one-byte write dirties bitmap, data, and inode blocks:
`W(3)=8`. An effect adds one effect-table block, so `W(4)=10`; the measured
extra is 2 writes. A replay dirties nothing, so its extra cost is 0. The
largest effect touches about six blocks, which is within
`MAXOPBLOCKS = 10`. The 124-byte log header is below the 512-byte header
capacity. For linear probing at load factor `alpha`, the unsuccessful-search
estimate is

`E[probes] ~= 1/2 * (1 + 1/(1-alpha)^2)`.

Measurements followed this curve until finite-table saturation.

## Problems met and limits

The main failures were lost inode helpers during a merge, an untyped
variadic prototype, stale `fs.img` files, a full-table test that could loop,
and split transactions that duplicated appends. The fixes restored the
helpers, typed the interface, rebuilt images, stopped on `EFFECT_EFULL`, and
kept the file change and key record in one transaction. Remaining limits are
no expiry, one global lock, a 32-bit fingerprint collision probability,
1024-byte payloads, only two operations, group-commit durability timing,
result-only records, the atomic-sector assumption, and no coordination with
ordinary `write()`.

## Parameter audit

All team-specific values are centralized in `kernel/effect.h`: table capacity
comes from `EFFECT_NBLOCKS`, the payload bound from `EFFECT_MAXN`, and all
operation/error results from the `EFFECT_*` constants. The effect test's cost
sizes are derived from `EFFECT_MAXN`, while the full-table test stops only at
`EFFECT_EFULL`; therefore changing `EFFECT_NBLOCKS` to 2 changes capacity
without requiring a test-code edit. The audit was completed against the
available guide material and repository implementation; a complete
page-by-page check of guide pages not present in the workspace still requires
the team's full guide copy.

## Viva preparation

The team prepared live-change drills for moving the recovery crash tick,
doubling the table, changing conflict and failure-recording policy, adding an
operation, changing the success result, and injecting crashes during
recovery. The ten-question script in `VIVA_DRILLS.md` is used for a mock viva
in which each member explains another member's code.
