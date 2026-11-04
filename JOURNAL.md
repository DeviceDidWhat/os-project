# Journal

## File helpers were lost during a merge

The first implementation of `do_append()` and `do_create()` was lost during a
merge conflict, leaving the effect syscall without its filesystem operations.
The helpers were restored in commit `9627d7f` in `kernel/effect.c`. The final
versions keep the caller's single `begin_op()`/`end_op()` transaction and
release every inode on failure.

## The effect prototype lost type checking

An early `effect()` declaration was variadic, which allowed incorrect argument
types to compile and hid mistakes in user programs. The interface was changed
to the typed declaration
`int effect(uint64, int, const char *, const void *, int)` in `user/user.h`,
with matching generated syscall wiring.

## A plain kernel build omitted new user programs

Running the ordinary kernel build did not rebuild the filesystem image, so a
new user program could be compiled locally but still be absent from the
guest's `fs.img`. The Makefile keeps user programs in the `fs.img`
dependency, and the documented workflow explicitly runs `make fs.img` before
booting tests.

## A new kernel was paired with an old filesystem image

Booting a newly changed kernel with an old image produced a clear panic rather
than a valid test result because the on-disk effect-table layout and image
contents were stale. Rebuilding the image from scratch before validation fixes
the mismatch; crash/replay tests then copy that pristine image for each run.

## A full-table test could loop forever

The first full-table test assumed a fixed capacity and could continue
indefinitely when the expected refusal was not reached. The current test
increments keys until `EFFECT_EFULL`, exits on any other negative result, and
therefore also works when `EFFECT_NBLOCKS` changes.

## The same-key race duplicated an append

With `EFFECT_USE_KEYLOCK 0` (and `EFFECT_RACE_YIELDS 3` to widen the window),
`break do_append` fired three times during one `effecttest race` run: pids 4,
5 and 6 each reached `do_append` with `key = 0xabcd` while `info threads`
showed the other CPU still inside `sys_effect`, because all three had called
`effect_lookup` (absent) before any of them had called `effect_insert`, and
only the fourth child's lookup returned 1; the console then printed
`RACE count=3` (`gdb_session.log`, session 1).

The fix is the sleep-lock that `key_lock()` holds around lookup, work and
insert, so two callers with the same key can never both miss the table: with
`EFFECT_USE_KEYLOCK 1` the same session shows `do_append` reached exactly
once and `RACE count=1` (`gdb_session.log`, session 2).

## `make clean` deleted the GDB session log

The Makefile's `clean` rule still contained xv6's original `rm -f ... *.log ...`
glob, which matches `gdb_session.log` in the repository root. Running
`make clean` (which `tools/measure.sh buildprobe` does) silently removed the
required GDB evidence file. It was restored from git and `*.log` was removed
from that line of the `clean` rule; a following `make clean` now leaves the file.
Lesson: evidence files must not sit where a build-clean glob can reach them.

## The packaging script was not executable, and had a corrupt-archive fallback

`./package.sh` failed with "Permission denied" because the file mode in git was
644, and on a machine without `zip` or a `python` binary it fell back to GNU
`tar -a`, which cannot write zip files and would have produced a tar file named
`.zip`. The script is now executable and tries `zip`, then `python3`/`python`,
then `bsdtar`, and stops with an error otherwise. Lesson: run the packaging
script and open the archive before the day it is needed.

## A bad `EFFECT_MAXN` would only have failed at run time

The payload limit is a team parameter, but nothing checked it: a value above
one page, or above what one log transaction can hold, would have shown up as a
kernel panic ("too big a transaction") during a hidden test. Two
`_Static_assert`s in `kernel/effect.c` now reject such a value at build time
(`1024` and `4096` build, `8192` does not).
