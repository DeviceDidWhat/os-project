# Parameter and Hard-Coding Audit

## Authoritative parameters

The shared parameter header is [kernel/effect.h](./kernel/effect.h), included
by the kernel and effect tests. The implementation uses:

| Requirement | Authoritative setting | Verification |
|---|---|---|
| Effect-table capacity | `EFFECT_NBLOCKS` and derived `EFFECT_NENTRIES` | `effect_lookup()` loops over `EFFECT_NENTRIES`; `mkfs` reserves `EFFECT_NBLOCKS`. |
| Payload limit | `EFFECT_MAXN` | `sys_effect()` rejects larger payloads; `effecttest` allocates and measures using `EFFECT_MAXN`. |
| Conflict rule | `EFFECT_CONFLICT_POLICY` (0 = return `EFFECT_ECONFLICT`, 1 = return the stored result) and `EFFECT_ECONFLICT` | Matching keys compare the stored request fingerprint and return the shared constant. |
| Full-table result | `EFFECT_EFULL` | A lookup with no empty slot returns the shared constant before changing the file. |
| Invalid-request result | `EFFECT_EINVAL` | Argument validation and filesystem failures use the shared constant. |
| Cost model | `W(k) = 2k + 2` | Derived from `commit()`'s `k` log writes, one commit header, `k` home writes, and one clear header. |

The implementation does not duplicate table capacity, conflict policy,
payload limit, or error values in `kernel/effect.c`. The cost measurement now
derives its payload sizes from `EFFECT_MAXN`, so changing the limit changes the
test inputs too.

## Hard-coded-size audit

The required search in `kernel/effect.c` finds no literal table-size or
payload-size use. In the effect-specific user test, the previous measurement
values `64`, `256`, `512`, and `1024` were replaced by fractions of
`EFFECT_MAXN`; the full-table test already stops only when the syscall returns
`EFFECT_EFULL`. Fixed values that remain are test keys, filenames, and
deliberate invalid-address constants, not capacity or payload parameters.

The broader xv6 `usertests.c` contains unrelated memory and filesystem stress
constants; those are not effect-project parameters and are intentionally not
changed.

## Changed-parameter verification

The required two-image check is:

```sh
cp kernel/effect.h /tmp/effect.h.handin
sed -i 's/^#define EFFECT_NBLOCKS 1/#define EFFECT_NBLOCKS 2/' kernel/effect.h
make clean
make fs.img
./crashtest.sh append
./crashtest.sh create
# Run effecttest bigkey, conflict, full, create, and edges on fresh copies.
cp /path/to/fresh/fs.img /tmp/fs.img.nblocks2
cp /tmp/effect.h.handin kernel/effect.h
make clean
make fs.img
```

Result, run on 2026-11-04 on a copy of `HEAD` with only that constant changed
(checked by hand, output recorded here):

| Check | Result |
|---|---|
| `mkfs` | `nmeta 49 (... effect blocks 2)`: the table is blocks 47-48 |
| `effecttest full` | `FULL after 128 entries: r=-2 size 128->128 replay=1` (not 64) |
| `bigkey`, `conflict`, `create`, `edges` | the same lines as with one block |
| `./crashtest.sh append` / `create` | 16/16 and 16/16, `NOCRASH` at point 17 |

So nothing depends on the table having 64 entries. The hand-in image
(`EFFECT_NBLOCKS 1`) reports `FULL after 64 entries: r=-2 size 64->64 replay=1`.

## Open item: the team's own parameters

`kernel/effect.h` holds the reference values from the guide (1 table block,
1024-byte payload, conflict rule "reject with `-3`", failures not recorded). The handout
gives each team its own parameters (page 20 of the handout says so), but only
that page was available while this was built. Before hand-in, compare the
constants in `kernel/effect.h` with the parameters assigned to this team in the
full handout and change any that differ. That includes the op codes
(`EFFECT_APPEND 1`, `EFFECT_CREATE 2`) and the error return values (`-1` invalid,
`-2` table full, `-3` key conflict): they are the guide's defaults, not
confirmed handout values. Then `make clean`, rerun
the `effecttest` checks and both crash sweeps (`PACKAGING.md`), and regenerate
the graphs. The conflict rule is
the single constant `EFFECT_CONFLICT_POLICY` (drill 3 in `VIVA_DRILLS.md`).
If the team's rule is something else (for example, overwrite the record),
add a new policy value in that one `if` in `sys_effect` and test it with
`effecttest conflict`.

## Parameter guards

A bad `EFFECT_MAXN` now fails the *build* instead of panicking at run time:
`kernel/effect.c` has two `_Static_assert`s. The payload must fit in one
`kalloc()` page (`EFFECT_MAXN <= PGSIZE`), and one effect must fit in one log
transaction: `(EFFECT_MAXN - 1) / BSIZE + 2 + 4 <= MAXOPBLOCKS` (data blocks
touched when the payload starts mid-block, plus bitmap, indirect, inode and
table block). Checked: `1024` (6 blocks) and `4096` (9 blocks) build;
`8192` is rejected with "EFFECT_MAXN must fit in one kalloc page". A larger
payload needs a larger `MAXOPBLOCKS` in `kernel/param.h` (which also grows the
log: `make clean`), and the 124-byte log header must stay under 512 bytes.
