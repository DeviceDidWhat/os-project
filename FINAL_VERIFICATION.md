# Final Verification Record

## Completed from repository evidence

- `CONTRIBUTIONS.md`, `JOURNAL.md`, `LIMITATIONS.md`, and `REPORT.md` are
  tracked by git.
- `REPORT.md` is 646 words and its crash, cost, probe, and regression numbers
  match the committed logs and `measurements/README.md`.
- `kernel/effect.h` has hand-in values:
  `EFFECT_USE_KEYLOCK=1`, `EFFECT_RACE_YIELDS=0`,
  `EFFECT_SPLIT_TXN=0`, `RECOVERY_CRASH_AT=0`, and
  `EFFECT_PROBE_LOG=0`.
- Existing evidence records append and create crash coverage for points 1–16,
  `NOCRASH` at point 17, one-copy replay, the expected effect-test outputs,
  and `ALL TESTS PASSED`.
- The final documentation commit is small (`ee41fba`, three files changed).

## Package check

`package.sh` was run successfully and produced `Team_Name_problem_no.zip`.
The archive was inspected with Python: it contained 38 entries, including all
four required documentation files, and no `crashlogs/`, `testlogs/`,
`racelogs/`, `measurements/`, or `gdb_session.log` entries. Evidence remains
separate until course staff confirms the required submission form.

## Not verified here

- A fresh clone was not built or booted because `make`, the RISC-V toolchain,
  and QEMU are unavailable in this environment. Therefore no fresh-clone
  output is claimed.
- Three drills per member were not performed by this agent and require team
  members to record names, timings, and results in `VIVA_DRILLS.md`.
- The history does not meet a strict two-day cadence: there is a
  2026-10-23 to 2026-10-27 gap. It also contains an earlier large measurement
  commit (`0968758`); this is disclosed rather than rewritten.
