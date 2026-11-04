# Packaging and Final Verification

## Package contents

Run:

```sh
./package.sh
```

This creates `Team_Name_problem_no.zip` from the first root commit
(`Initialized the repo`) through the current worktree. It includes files
reported by `git diff --name-only`, current untracked deliverables, and
`CONTRIBUTIONS.md`.

The script excludes `crashlogs/`, `testlogs/`, `racelogs/`, `measurements/`,
and `gdb_session.log` by default. The course-staff decision about whether
these evidence logs belong in the archive was not available in the repository
or this environment. Until staff confirms otherwise, submit them separately.
If staff requires them inside the archive, run:

```sh
INCLUDE_EVIDENCE=1 ./package.sh
```

## Fresh-clone verification

From a fresh clone, run:

```sh
make clean
make
make fs.img
```

Then boot QEMU and run:

```text
usertests -q
```

The expected final checks are:

```sh
./crashtest.sh append   # 16/16
./crashtest.sh create   # 16/16
```

On separate fresh images, run `effecttest` with `bigkey`, `conflict`, `full`,
`create`, `edges`, `race`, `cost`, `probes`, and `timing`, and compare each
line with the committed logs and report.

## Hand-in knob check

The final values must be:

```text
EFFECT_USE_KEYLOCK 1
EFFECT_RACE_YIELDS 0
EFFECT_SPLIT_TXN 0
RECOVERY_CRASH_AT 0
```

`EFFECT_PROBE_LOG` must also be `0` in the hand-in kernel; probe logging is
measurement-only.

## Git-history audit

The history has regular notes on most active days, but it does not satisfy a
strict “at least every two days” rule: the root history has a gap from
2026-10-23 to 2026-10-27. The final history also contains a large measurement
commit (`0968758`, roughly 9,500 inserted lines), so the team should confirm
with staff whether evidence-generation commits count as a “giant final
commit.” This is reported explicitly rather than silently rewriting history.

## Completion checklist

| Requirement | Status |
|---|---|
| Four required documentation files committed | Complete; tracked in git |
| Typed report fits two handwritten pages | Draft reduced to 646 words; hand-copy required |
| Report numbers match committed logs | Verified against `crashlogs/` and `measurements/` |
| Three drills per member | Pending team records and timings |
| Fresh-clone verification output saved | Not run in this environment; save raw output before submission |
| `package.sh` archive contents checked | Complete locally; evidence excluded pending staff decision |

The required clean-build, QEMU, crash-harness, and fresh-clone verification
could not be executed here because `make`, the RISC-V toolchain, and QEMU are
unavailable. No unrun test is presented as passed.
