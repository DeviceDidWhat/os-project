# Limitations

These are the design limits of the submitted implementation and the reason
each matters.

1. **No expiry:** effect records are never reclaimed, so the fixed table
   eventually fills and new keys return `EFFECT_EFULL`.
2. **One global lock:** `effectlock` serializes all effects, including
   unrelated keys, limiting concurrency.
3. **32-bit fingerprint:** request identity uses a 32-bit FNV-1a tag, so
   different requests have an approximately `2^-32` collision chance.
4. **Payload limited to 1024 bytes:** `EFFECT_MAXN` bounds the copied payload
   and keeps the operation within the xv6 log's transaction capacity.
5. **Only two operations:** the interface supports only append-to-file and
   create-empty-file, not arbitrary filesystem mutations.
6. **Return is not a durability guarantee:** xv6 group commit can delay the
   physical write even after the syscall has returned.
7. **Only results are stored:** the table records the key, request tag, and
   integer result, not the original payload or file contents.
8. **Atomic-sector assumption:** correctness relies on the filesystem's
   sector/block write and recovery model; it does not model torn sectors.
9. **Ordinary `write()` is not coordinated:** a normal write can occur
   outside the effect table and is not deduplicated or atomically paired with
   an effect request.
10. **Recovery-crash coverage is narrow:** recovery crashes are tested for
    one scenario only (crash at tick 12, a second crash before the 2nd
    recovery write, then a normal boot; see `crashlogs/recovery/`). Other
    recovery crash points are argued (installing a block is idempotent), not
    run.
11. **The crash model is coarse:** a "crash" is a panic placed just before a
    disk write, so a block write is never torn half-way; atomic block writes
    are modelled, not tested. The argument that a 124-byte log header fits
    in one 512-byte sector is what justifies this.
12. **Crash sweeps cover one request shape:** the 16-point sweeps use one key
    and a 6-byte append to an empty file (one block allocated), and one
    CREATE. Other shapes (an append that spans two blocks, or grows into the
    indirect block) are covered by the block-budget argument and the cost
    measurements, not by their own crash sweeps. All crash runs use one CPU.
13. **Race evidence is statistical:** the same-key race test runs 4 processes
    on 3 CPUs; 12/12 runs gave one copy with the lock on and 3 copies with it
    off. That shows the lock is needed and sufficient for this test, not for
    every interleaving. Different keys are serialised by the same lock.
14. **The path is part of a request's identity as written:** the same file
    under two spellings (`log.txt` and `./log.txt`) has two different
    fingerprints, so reusing a key with the other spelling returns
    `EFFECT_ECONFLICT` rather than a replay.
15. **A replay does not look at the file again:** it returns the stored result
    even if the file has since been deleted or changed. That is what makes it
    free (0 disk writes), and what makes it safe to retry, but it also means
    the table cannot tell a caller that the effect has since been undone.
16. **A short append is recorded as it happened:** if the disk fills part-way
    through an APPEND, the bytes that fitted stay in the file and that partial
    count is the stored result (a replay returns it). xv6's log cannot roll a
    transaction back, so the effect is exactly-once but not all-or-nothing.
    Only an append that could not write a single byte fails with `-1` and is
    not recorded, so the same key can succeed later (`effecttest nospace`).
