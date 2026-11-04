# Exactly-Once Filesystem Effects

## Problem and idea

After a crash, a client may retry because it cannot tell whether its reply was
lost. Retrying a plain append can duplicate the bytes. We add
`effect(key, op, path, buf, n)`: the key identifies one request, and the file
change plus its result are committed in one xv6 log transaction. A retry finds
the recorded request and returns its result without changing the file.

## Design and correctness

`mkfs` reserves the effect table after the bitmap. With the hand-in parameters
it is block **47**, one 1024-byte block containing 64 entries of 16 bytes.
Each entry stores a 64-bit key, integer result, and 32-bit FNV-1a fingerprint.
Linear probing resolves slots; one global sleep-lock protects lookup, work,
and insertion.

`sys_effect` validates arguments and copies the payload into kernel memory
before `begin_op()`. `do_append` and `do_create` then modify the inode without
starting another transaction. The operation and table insertion finish with
one `end_op()`. Failed operations are not recorded because
`EFFECT_RECORD_FAILURES=0`.

Let **B** mean neither the file change nor its key record is durable, and **A**
mean both are durable. The commit header is the atomic transition: before it,
recovery discards the transaction; after it, recovery installs the complete
log. In A, a matching retry returns the saved result and does not write.

The append logs give the following real crash regions:

| Region | Ticks and event | Result after reboot |
|---|---|---|
| R1 | 1–5, `log_write` | B; only memory is dirty |
| R2 | 6–9, `write_log` | B; no commit header |
| R3 | 10, before COMMIT header | B; atomic point not crossed |
| R4 | 11–14, home writes | A after recovery replays the log |
| R5 | 15, CLEAR header; 16, reply lost | A; retry returns the result |

Thus ticks 1–10 safely retry the append, while ticks 11–16 replay it without
duplicating it. Tick 17 printed `NOCRASH r=6`. Create has the same 1–16
boundary and replays `r=0, exists=1`. A separate recovery crash (the machine crashed at tick 12, then crashed
again during recovery, before the second recovery write) was followed by a
normal boot that re-installed all four blocks and then `REPLAY r=6 count=1`.

## Results

The normal append and create logs cover all 16 crash points and report exactly
one result after replay. The split-transaction control produced two copies at
points 9–15. The committed tests report:

```text
BIGKEY a=1 b=1 count=2
CONFLICT first=3 second=-3 A=1 B=0
FULL after 64 entries: r=-2 size 64->64 replay=1
CREATE first=0 replay=0 newkey-same-name=-1
```

The edge cases all return `-1` except the first key-0 append, which returns
1; the replay leaves count 1. `usertests -q` reports `ALL TESTS PASSED`.

## Cost

If a transaction dirties `k` distinct blocks, commit writes `k` log copies,
one commit header, `k` home copies, and one clear header:
`W(k) = 2k + 2`. A fresh ordinary write dirties bitmap, data, and inode:
`W(3)=8`. An effect adds the table block: `W(4)=10`, so extra cost is 2.
A replay dirties nothing: extra cost is 0. The largest supported effect uses
about six blocks, below `MAXOPBLOCKS=10`; the 124-byte log header is below the
512-byte disk sector, so its write is atomic. For load factor `alpha`, unsuccessful linear probing is
approximately `E[probes] = 1/2(1 + 1/(1-alpha)^2)`, matching measurements
until finite-table saturation.

## Problems and limits

Real failures included lost inode helpers during a merge, an untyped variadic
prototype, stale `fs.img`, a full-table loop, and split transactions. Fixes
restored the helpers, typed the interface, rebuilt images, stopped at
`EFFECT_EFULL`, and kept both changes in one transaction. Limits are no expiry,
one global lock, 32-bit fingerprint collisions, 1024-byte payloads, only two
operations, result-only records, the atomic-sector assumption, and no
coordination with ordinary `write()`.

## Parameter and viva checks

Parameters are centralized in `kernel/effect.h`; effect tests derive payload
sizes from `EFFECT_MAXN` and capacity from `EFFECT_EFULL`. The hand-in knobs
are lock 1, race yields 0, split transaction 0, recovery crash 0, and probe
logging 0. `VIVA_DRILLS.md` contains the live-change drills and ten questions.
