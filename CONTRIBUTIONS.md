# Contribution Highlights

## Kavya Bhanvadia

Git identities: `Kavya`, `Kavya Bhanvadia`  
Commits: 8 authored work commits (`Kavya`) + 14 pull-request merge commits
(`Kavya Bhanvadia`, the account that merged the team's PRs)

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
Commits: 12 authored commits (`KrishKyada`) + 3 pull-request merge commits
(`Krish`, the same e-mail address as `KrishKyada`)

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

Commits: 5 authored commits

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

## Git authorship note

`git shortlog -sne HEAD` (checked 2026-11-04) shows three authors with work
commits: `Kavya` (8), `KrishKyada` (12) and `Maitry Gami` (5). The 17 merge
commits are pull-request merges. No commit is authored under the name
**Krish Dhamsaniya**. The eight documentation and packaging commits of
2026-11-04 (`0e8f808`, `d4e985f`, `40f7b83`, `b6278c6`, `3ce0497`, `ee41fba`,
`2d75b1e`, `b81c316`) are authored by `KrishKyada`. The work credited to Krish
Dhamsaniya above is review and coordination, which does not show up as
commits. If any of those commits were made on behalf of another team member,
the team should say so explicitly at the viva, because the git history is what
the evaluators will see.
