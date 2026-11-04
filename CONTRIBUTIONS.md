# Contribution Highlights

## Kavya Bhanvadia

Git identities: `Kavya`, `Kavya Bhanvadia`  
Raw shortlog entries: 8 (`Kavya`) + 14 (`Kavya Bhanvadia`)

Highlighted work:

- `kernel/log.c`: added crash ticks and disk-write accounting.
- `kernel/effect.c`: implemented table hashing/fingerprints, the global
  effect lock, and the complete `sys_effect()` transaction path.
- `user/effecttest.c`: created the original effect-test skeleton.
- `tools/measure.sh`, graph scripts, `measurements/`, and `graphs/`: added
  cost, timing, probe, and user-test measurements and visualizations.
- `README`: documented the measurement and validation procedures.

Representative commits: `bbbf20a`, `a41bfda`, `4691cd8`, `0968758`.

## Krish Kyada

Git identities: `KrishKyada`, `Krish`  
Raw shortlog entries: 23 (`KrishKyada`) + 2 (`Krish`)

Highlighted work:

- `kernel/sysproc.c`: implemented `sys_crashat()`.
- `user/crashdemo.c` and `Makefile`: added the crash-counter demonstration
  program and included it in the filesystem image.
- `kernel/effect.c`: implemented `do_append()` and `do_create()`, including
  inode cleanup and transaction ownership.
- `user/effecttest.c`: added the `bigkey`, `conflict`, `full`, `create`, and
  `edges` validation commands.
- Initial effect/crash syscall declarations and user stubs in the syscall
  interface.

Representative commits: `282688f`, `9627d7f`, `83a6c4e`.

## Maitry Gami

Raw shortlog entries: 5

Highlighted work:

- `kernel/effect.h`: defined operation codes, result codes, table entry
  format, and tunable limits.
- `kernel/fs.h`, `kernel/fs.c`, and `mkfs/mkfs.c`: reserved and initialized
  the on-disk effect table.
- `kernel/effect.c`: implemented effect-table lookup and insertion helpers.
- `crashtest.sh`, `racetest.sh`, and committed logs: added crash consistency,
  race, negative-control, and recovery-crash testing.
- `JOURNAL.md` and related README documentation.

Representative commits: `02b068b`, `fdbb776`, `1091d97`, `85b53fb`,
`033d55b`.

## Krish Dhamsaniya

Highlighted work:

- Reviewed the final implementation against the issue requirements and
  checked that the effect operation, crash, replay, table-full, conflict, and
  edge-case scenarios were represented in the evidence.
- Organized the final submission material, including the contribution
  highlights, design journal, limitations, and raw test-log checklist.
- Helped prepare the team for the viva by reviewing the transaction boundary,
  crash-recovery behavior, locking trade-offs, table capacity, and known
  limitations.
