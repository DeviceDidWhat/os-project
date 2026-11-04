# Parameter and Hard-Coding Audit

## Authoritative parameters

The shared parameter header is [kernel/effect.h](./kernel/effect.h), included
by the kernel and effect tests. The implementation uses:

| Requirement | Authoritative setting | Verification |
|---|---|---|
| Effect-table capacity | `EFFECT_NBLOCKS` and derived `EFFECT_NENTRIES` | `effect_lookup()` loops over `EFFECT_NENTRIES`; `mkfs` reserves `EFFECT_NBLOCKS`. |
| Payload limit | `EFFECT_MAXN` | `sys_effect()` rejects larger payloads; `effecttest` allocates and measures using `EFFECT_MAXN`. |
| Conflict result | `EFFECT_ECONFLICT` | Matching keys compare the stored request fingerprint and return the shared constant. |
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

With `EFFECT_NBLOCKS=2`, the table has twice the derived slots, and `full`
must continue until the actual `EFFECT_EFULL` response rather than stopping at
64 entries. The committed normal-image evidence reports 64 entries and an
unchanged size at refusal:

`FULL after 64 entries: r=-2 size 64->64 replay=1`

The local environment used for this audit does not provide `make`, the RISC-V
toolchain, or QEMU, so the changed-parameter build and runtime rerun are
documented but not claimed as executed here. The original image's raw logs
remain in `testlogs/`.
