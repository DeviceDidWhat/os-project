# Handwritten Figures

## 1. Disk layout

Draw a horizontal block strip labelled:

`0 boot | 1 super | 2..32 log | 33..45 inode blocks | 46 bitmap | 47 effect table | 48.. data`

Annotate block 47 as reserved by `mkfs`, marked used in the bitmap, and
containing 64 entries x 16 bytes. Mark the log header/data region separately.

## 2. Commit timeline

Draw a left-to-right timeline for one append:

`log_write x5 (ticks 1-5) -> write_log x4 (6-9) -> COMMIT header (10) -> home writes x4 (11-14) -> CLEAR header (15) -> end_op/reply (16)`

Place a thick vertical line at the COMMIT header between ticks 10 and 11 and
label it **single atomic moment**. Above the line write `B: no durable effect`;
below it write `A: effect + key record durable`. Draw a crash arrow before
each numbered tick. Show recovery after any R4/R5 crash re-installing the
committed log before replay.

## 3. Crash-point versus copies

Draw a bar chart with crash points 1 through 16 on the x-axis and copies after
reboot/replay on the y-axis. The correct bars are all height **1**. Add a
second patterned series labelled `split transaction` with height 2 at points
9-15 and height 1 elsewhere. Caption it: “One transaction preserves exactly
once; splitting permits duplicate replay.”
