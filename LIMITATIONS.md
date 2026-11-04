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
10. **Recovery-crash coverage is conditional:** recovery crashes are covered
    only when the separate `RECOVERY_CRASH_AT` build and Issue 14 part 2
    harness are included and run.
