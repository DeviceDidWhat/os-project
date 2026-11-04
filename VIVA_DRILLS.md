# Viva Drills

These drills are intended to be performed on a temporary branch from a clean
baseline. Record the elapsed build/test time, then delete the branch and
restore the hand-in configuration.

## Scratch-branch procedure

```sh
git switch -c viva-drills
git status --short
# perform exactly one drill at a time
make clean
make fs.img
# run the smallest relevant test
git switch <original-branch>
git branch -D viva-drills
```

Do not use the resulting `fs.img` for another drill: table-full and
failure-recording tests consume persistent table entries.

## Live changes and answers

### 1. Crash after the k-th install write

Current code calls `crash_tick()` immediately before `bwrite(dbuf)`. Moving it
below `bwrite(dbuf)` means the k-th home block has already reached disk when
the crash is injected. The committed log header still determines recovery:
if the commit header was durable, recovery replays all logged home blocks and
the result remains exactly once; if the commit header was not durable, the
uncommitted log is discarded. The observable crash boundary moves from
“before write k” to “after write k”.

Drill: move the tick below `bwrite`, rebuild, run the append crash harness, and
compare the crash-point/copy graph with the baseline. Restore the original
location afterward.

### 2. Two-block table

Set `EFFECT_NBLOCKS` to `2` in `kernel/effect.h`, rebuild both the kernel and
`fs.img`, and run `effecttest full` on a fresh image. `EPB` remains derived
from the entry size, so the capacity becomes 128 entries without changing
the test. The full test must stop at the actual `EFFECT_EFULL` response, not
at a literal 64.

### 3. Reused key returns the old result

Set `EFFECT_CONFLICT_POLICY` to `1` in `kernel/effect.h` (the conflict rule is
a parameter, not a line in the logic; policy 1 returns the stored result
instead of `EFFECT_ECONFLICT`). A reused key
with a different request then falsely reports success (or the old byte count)
without applying the new request. The key becomes an idempotency key rather
than a request-identity check; clients cannot detect accidental key reuse.
The `conflict` test should expose this behavior.

### 4. Record failures

Set `EFFECT_RECORD_FAILURES` to `1`. Failed operations such as append-to-a
missing file are inserted into the table with result `EFFECT_EINVAL`.
Replaying the identical failed request returns `-1` without retrying the
filesystem operation. This consumes a table slot for a failure and makes
transient failures permanent for that key, so the policy must be intentional.

### 5. Add `OVERWRITE` or `TRUNCATE`

Add a new operation constant, validate its arguments, implement a helper that
changes the inode inside the caller's transaction, and include the operation
and payload in the fingerprint. Before accepting it, count its worst-case
distinct dirty blocks: data blocks freed or written, inode block, bitmap block,
the effect-table block, and any indirect block. The total must remain at most
`MAXOPBLOCKS` (10), or the operation must reject large requests or be split
only with a design that preserves the single atomic transaction.

### 6. Return the file offset

Change `do_append` to save the old `ip->size` and return that offset instead
of `writei`'s byte count. The success result is then the location at which
the append began. The offset is recorded and replayed from the table, so a
retry returns the same offset and does not append again. Failure remains
`EFFECT_EINVAL`.

### 7. Extend the crash to recovery

Build a second kernel with `RECOVERY_CRASH_AT=N`, boot it after a committed
transaction is left in the log, and then boot the normal kernel again. A
recovery crash may leave only some home blocks installed, but the committed
log remains available; the next boot replays the complete transaction.
The final replay must still show one payload copy. This drill validates
recovery idempotence separately from syscall-time crashes.

## Ten-question mock viva

Each member should answer these without looking at the code, then explain
another member's implementation.

1. **Why can a retry duplicate an append?**  
   The caller may lose the reply after the disk change commits, so it cannot
   distinguish “not done” from “done”; a plain retry writes the bytes again.

2. **What does the key identify?**  
   It identifies one logical request. The fingerprint additionally checks
   that a reused key carries the same operation, path, and payload.

3. **Why must the file change and table insert share one transaction?**  
   Otherwise a crash can make one durable without the other, allowing a retry
   to duplicate the file change or suppress an operation that never happened.

4. **Where is the atomic point?**  
   The commit-header write: before it, recovery discards the transaction;
   after it, recovery installs the complete logged transaction.

5. **What happens at each crash region?**  
   Ticks 1-10 are before the commit header and replay safely; ticks 11-16
   are after it and replay the recorded result without changing the file.

6. **Why copy the payload before `begin_op()`?**  
   A bad user pointer must fail before any transaction starts, and the helper
   requires a kernel address. It also avoids a user-memory fault mid-commit.

7. **Why does the global lock exist?**  
   It closes the lookup-to-insert race: two callers with the same absent key
   cannot both perform the effect before either records the key.

8. **How is the log budget justified?**  
   Count every distinct dirty block, including bitmap, data, inode, indirect,
   and effect-table blocks. The worst supported operation must stay within
   `MAXOPBLOCKS=10`. `kernel/effect.c` also checks this at build time with two
   `_Static_assert`s on `EFFECT_MAXN`.

9. **Why can the table fill, and how are collisions handled?**  
   There is no expiry or reclamation. Linear probing searches from the hashed
   slot, and a full probe without an empty entry returns `EFFECT_EFULL`.

10. **What are the important limitations?**  
    There are only two operations, a 1024-byte payload limit, one global lock,
    no record expiry, a 32-bit fingerprint collision risk, result-only
    records, and no coordination with ordinary `write()`.

## Practice status

### Reference run (2026-11-04, scratch copies, one-CPU QEMU)

Every drill was applied to a scratch copy of the committed tree, built with
`make clean`, and tested (the helper script and raw output were removed to keep
the submission lean; the table is the record). Practise each change by hand;
the table and the answers above are the answer key.

| # | Change | Observed result | Elapsed |
|---|---|---|---|
| 1 | crash tick moved below `bwrite` | `./crashtest.sh append`: 16/16 PASS; recovery lines at ticks 11-15 as before; points now read "AFTER home write" | 401 s (full sweep) |
| 2 | `EFFECT_NBLOCKS 2` | `FULL after 128 entries: r=-2 size 128->128 replay=1` | 44 s |
| 3 | `EFFECT_CONFLICT_POLICY 1` (conflict returns the old result) | `CONFLICT first=3 second=3 A=1 B=0`: the second request is reported as success but not applied | 44 s |
| 4 | `EFFECT_RECORD_FAILURES 1` | append to a missing file: `first=-1`; after the file is created the same key still gives `-1`, size 0: the failure is permanent | 44 s |
| 5 | `OVERWRITE` op (offset 0) | `ov=[abcZZZ]`, replay leaves `ZZZZZZ` untouched and returns 3, a different payload with the same key gives -3 | 44 s |
| 6 | return the offset | `first=5 replay=5 size=7`: the offset is stored and replayed, nothing is appended twice | 44 s |
| 7 | crash during recovery | tick 12 crash, then a panic before the 2nd recovery write (2 recovery lines), then a normal boot re-installs all 4 blocks: `REPLAY r=6 count=1` | 41 s |

Drill 1 note: `install_trans` only runs after the commit header is durable, so a
tick placed after `bwrite` there is always in the "committed" regime; the
"commit header not durable" case in the answer above applies to the earlier
ticks. The 16/16 result confirms the answer.

### Still to be recorded by the team

This run shows the drills are feasible and the answers are right. It does not
count as the members' own practice. Each member should do at least three drills
by hand and record the name, drill number, elapsed time and mock-viva partner
here:

| Member | Drill | Time | Mock-viva partner |
|---|---|---|---|
| | | | |
