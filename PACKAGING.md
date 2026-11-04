# Packaging and Final Verification

## Package contents

Run:

```sh
./package.sh <YourTeamName>_5.zip
```

With no argument it writes the placeholder name `Team_Name_problem_no.zip`; the
handout wants `Team_Name_problem_no` with your real team name and this
problem's number (5), so pass the real name as the argument. It creates the zip from the first root commit
(`Initialized the repo`) through the current worktree. It includes files
reported by `git diff --name-only`, current untracked deliverables, and
`CONTRIBUTIONS.md`.

The script excludes `crashlogs/`, `testlogs/`, `racelogs/`, `measurements/`
and `gdb_session.log` by default. The course-staff decision about whether
these evidence logs belong in the archive was not available in the repository
or this environment. Until staff confirms otherwise, submit them separately.
If staff requires them inside the archive, run:

```sh
INCLUDE_EVIDENCE=1 ./package.sh
```

## Fresh-clone verification

From a fresh clone, by hand: `make clean`, `make fs.img`, boot, `usertests -q`
(expect `ALL TESTS PASSED`), `./crashtest.sh append` (16/16),
`./crashtest.sh create` (16/16), and each `effecttest` sub-command on a fresh
copy of `fs.img` (`bigkey`, `conflict`, `full`, `create`, `edges`, `cost`,
`mix` and `race` with `-smp 3`), comparing each output line with the expected
values in `FINAL_VERIFICATION.md`. A full check like this passed on 2026-11-04;
the checking script and its raw output were removed to keep the submission
lean, and `FINAL_VERIFICATION.md` is the written record.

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

The history has regular notes on most active days (commit dates: 2026-10-23 ×2,
10-27 ×1, 10-28 ×1, 11-01 ×4, 11-02 ×3, 11-03 ×18, 11-04 ×13), but it does not
satisfy a strict “at least every two days” rule: there are two gaps longer
than two days, 2026-10-23 to 10-27 and 10-28 to 11-01. The final history also contains a large measurement
commit (`0968758`, roughly 9,500 inserted lines), so the team should confirm
with staff whether evidence-generation commits count as a “giant final
commit.” This is reported explicitly rather than silently rewriting history.

## Completion checklist

| Requirement | Status |
|---|---|
| Four required documentation files committed | Complete; tracked in git |
| Typed report fits two handwritten pages | Draft is about 670 words; hand-copy required |
| Report numbers match committed logs | Verified against `crashlogs/` and `measurements/` |
| Three drills per member | The seven drills were run once on scratch copies (results in `VIVA_DRILLS.md`); each member's own practice and times are still to be recorded |
| Fresh-clone verification output saved | Complete on 2026-11-04, all checks passed (recorded in `FINAL_VERIFICATION.md`) |
| Changed-parameter run (`EFFECT_NBLOCKS 2`) | Complete (recorded in `FINAL_VERIFICATION.md`) |
| `package.sh` archive contents checked | Complete: 45 entries; script fixed (executable bit, zip fallback); evidence excluded pending staff decision |
| Team-specific parameters confirmed against the full handout | Open: see `FINAL_VERIFICATION.md` |
