# Journal

## The same-key race, seen in GDB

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
