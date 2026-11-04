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

Change the conflict branch from `EFFECT_ECONFLICT` to `e.result`. A reused key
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
   `MAXOPBLOCKS=10`.

9. **Why can the table fill, and how are collisions handled?**  
   There is no expiry or reclamation. Linear probing searches from the hashed
   slot, and a full probe without an empty entry returns `EFFECT_EFULL`.

10. **What are the important limitations?**  
    There are only two operations, a 1024-byte payload limit, one global lock,
    no record expiry, a 32-bit fingerprint collision risk, result-only
    records, and no coordination with ordinary `write()`.

## Practice status

The repository records baseline crash, recovery, table-size, conflict, and
failure-policy behavior in the report and test logs. The live edits above
were not timed or executed in this environment because the RISC-V toolchain,
`make`, and QEMU are unavailable; run the scratch-branch procedure before
submission and record each member's elapsed time and mock-viva partner.
