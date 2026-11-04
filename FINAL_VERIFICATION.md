# Final Verification Record

Checked on 2026-11-04 (first against commit `0568d44`, then against the final
working tree). The checking script and its raw output folder were removed
afterwards to keep the submission lean, so this file is the written record of
what was run and what it showed. To repeat the check by hand, follow the steps
in `PACKAGING.md`.

## Final run on the working tree: all checks passed

A scratch copy of the working tree (tracked and untracked files, ignored files
left out) was built from scratch with `make clean && make kernel/kernel fs.img`,
and every line below was checked on fresh copies of `fs.img`. An earlier run on
a clone of the committed `0568d44` also passed, before the final-review
changes listed below.

| Check | Result |
|---|---|
| Clean build | PASS: 0 compiler warnings (2 linker notes about RWX segments) |
| Layout | `nmeta 48 (... effect blocks 1)`: table at block 47 |
| Hand-in knobs and conflict policy | PASS: `EFFECT_USE_KEYLOCK=1 EFFECT_SPLIT_TXN=0 EFFECT_RACE_YIELDS=0 RECOVERY_CRASH_AT=0 EFFECT_PROBE_LOG=0 EFFECT_CONFLICT_POLICY=0`; no probe logging in the kernel |
| `hello_effect` | PASS: `first=1 replay=1 size=1` |
| `effecttest bigkey` | PASS: `a=1 b=1 count=2` |
| `effecttest conflict` | PASS: `first=3 second=-3 A=1 B=0` |
| `effecttest full` | PASS: `after 64 entries: r=-2 size 64->64 replay=1` |
| `effecttest create` | PASS: `first=0 replay=0 newkey-same-name=-1` |
| `effecttest edges` | PASS: key 0 appends once, the six invalid cases return -1 |
| `effecttest cost` | PASS: `8 / 10 / 0` for 1-1024 bytes, `6 / 8` existing block, `10 / 12` spanning two blocks |
| No crash, then replay | PASS: `NOCRASH r=6`, `REPLAY r=6 count=1` |
| `effecttest race`, `-smp 3`, 3 runs | PASS: `RACE count=1` every time |
| `effecttest mix`, `-smp 3`, 2 runs | PASS: 36 effects from 3 processes land once while a 4th does 40 ordinary writes (20480 bytes intact); replaying all 36 keys changes nothing |
| `usertests -q` | PASS: `ALL TESTS PASSED` |
| `./crashtest.sh append` | PASS: 16/16, `NOCRASH` at point 17 |
| `./crashtest.sh create` | PASS: 16/16, `NOCRASH` at point 17 |

## Changes made in the final whole-project review

1. **Build-time parameter guards** (`kernel/effect.c`): two `_Static_assert`s
   reject an `EFFECT_MAXN` that does not fit in one `kalloc()` page or that
   would let one effect exceed `MAXOPBLOCKS` blocks (`1024` and `4096` build,
   `8192` is rejected). Before, such a value would only have shown up as a
   kernel panic during a hidden test.
2. **The conflict rule is now a parameter** (`EFFECT_CONFLICT_POLICY` in
   `kernel/effect.h`: 0 = return `EFFECT_ECONFLICT`, 1 = return the stored
   result). The handout says parameters must never be written into the logic;
   the rule used to be an expression inside `sys_effect`. Both values were
   tested (`second=-3` and `second=3`).
3. **New test `effecttest mix`**: effects from three processes while a fourth
   process does ordinary writes through the same log, on 3 CPUs.
4. **`hello_effect`** now creates its file and shows a first call and a replay,
   instead of printing -1 for a missing file.
5. `package.sh` gained a team-name instruction in `PACKAGING.md`; `LIMITATIONS.md` gained two behaviours (path spelling is part
   of a request's identity; a replay does not re-check the file);
   `JOURNAL.md` gained three real entries.

## Changed-parameter check (`EFFECT_NBLOCKS 2`): passed

Built from `HEAD` with only that constant changed (`nmeta 49`, 2 effect
blocks): `full` stops at **128** entries (`r=-2 size 128->128 replay=1`),
`bigkey`/`conflict`/`create`/`edges` give the same lines, and both crash
sweeps are 16/16. Nothing is hard-wired to 64.

## Viva drills: run once on scratch copies

All seven drills in `VIVA_DRILLS.md` were carried out on scratch copies and
behaved as the answers there say. Elapsed time for each change including
`make clean`, the build and the smallest test: about 44 s, except the full
crash sweep of drill 1 (401 s). This shows the drills are feasible and the
written answers are right. It does **not** replace each member practising them
(see Open items).

## Documents and packaging

- `CONTRIBUTIONS.md`, `JOURNAL.md`, `LIMITATIONS.md` and `REPORT.md` are tracked by git.
- `REPORT.md` is about 670 words. Its crash, cost and probe numbers match
  `crashlogs/` and `measurements/`.
- `package.sh` builds the zip (45 entries, all implementation files plus the
  documentation, no logs). Two defects were fixed in this review: it was not
  executable (`./package.sh` failed with "Permission denied"), and without
  `zip` or a `python` binary it fell back to GNU `tar -a`, which cannot write
  zip and would have produced a corrupt archive. It now tries `zip`, then
  `python3`/`python`, then `bsdtar`, and otherwise stops with an error.

## Open items (cannot be closed by this repository alone)

1. **Team parameters.** `kernel/effect.h` holds the reference values (1 table
   block, 1024-byte payload, conflict rule "reject with -3", op codes 1 and 2,
   error codes -1/-2/-3). Only page 20 of the handout was
   available while building; the team must compare these with the parameters
   the full handout gives this team (table size, conflict rule, cost table) and
   change the constants if they differ. Everything reads them from one file, so
   a change is one line plus `make clean`.
2. **Each member's three drills.** Names, times and mock-viva partners are
   still to be recorded in `VIVA_DRILLS.md`.
3. **Evidence in the zip or separate.** Handout section 7 requires the raw logs
   with the graphs and a GDB log, but does not say whether they go in the zip.
   Ask course staff; `INCLUDE_EVIDENCE=1 ./package.sh` includes them.
4. **Git authorship.** There is no commit under the name Krish Dhamsaniya, and
   the documentation commits are authored by `KrishKyada` (see
   `CONTRIBUTIONS.md`). Decide how to present this at the viva.
5. **The 2-page handwritten report** still has to be written out by hand from
   `REPORT.md` and `FIGURES.md`.
6. **History cadence.** There are gaps of four days (2026-10-23 to 10-27 and
   10-28 to 11-01), and `0968758` is a large measurement commit. This is
   disclosed, not rewritten.
