// effect.h -- every tunable number for the effect() project lives here.
// Change a value here, run "make clean; make", and the whole system follows.
// Included by the kernel, mkfs and the user test program. Never hard-code
// these numbers in the logic (handout Section 7: per-team parameters must
// live in one place that is easy to change).
//
// Needs uint/uint64 (types.h) and BSIZE (fs.h): include those first.
#ifndef EFFECT_H
#define EFFECT_H

// ---- Table size --------------------------------------------------------
#define EFFECT_NBLOCKS 1    // disk blocks reserved by mkfs for the effect table
#define EFFECT_MAXN    1024 // largest payload accepted (bytes)

// ---- Operation codes (the "op" argument of effect()) -------------------
#define EFFECT_APPEND 1 // append n bytes of buf to the end of the file at path
#define EFFECT_CREATE 2 // create a new empty file at path

// ---- Error codes (return values of effect()) ---------------------------
#define EFFECT_EINVAL    (-1) // bad arguments / op failed
#define EFFECT_EFULL     (-2) // table full: NOTHING was done
#define EFFECT_ECONFLICT (-3) // key reused with a different request

// ---- Policy ------------------------------------------------------------
#define EFFECT_RECORD_FAILURES 0 // 1 = also remember failed (<0) results
// The conflict rule: what a reused key with a DIFFERENT request (other op,
// path or payload) returns. Either way nothing is changed.
//   0 = reject it: return EFFECT_ECONFLICT
//   1 = answer as if it were a replay: return the first request's stored result
#define EFFECT_CONFLICT_POLICY 0

// ---- Debug knobs -------------------------------------------------------
// Used to PROVE the lock is needed (the concurrency test). Leave at 1 and 0
// for hand-in.
#define EFFECT_USE_KEYLOCK 1 // 0 = no lock (buggy on purpose)
#define EFFECT_SPLIT_TXN   0 // 1 = end_op/begin_op between work and insert (buggy on purpose)
#define EFFECT_RACE_YIELDS 0 // >0 = yield() this many times between lookup and work

// Crash during log recovery (limitation #10): panic in install_trans before
// the Nth recovery write. 0 = off. Compile-time only; `make RECOVERY_CRASH_AT=N`
// overrides it so a second kernel can be built without editing this file.
#ifndef RECOVERY_CRASH_AT
#define RECOVERY_CRASH_AT 0
#endif

// Measurement only: 1 = effect_lookup prints "PROBE n=<slots examined>
// found=<1|0|-1>" for every lookup, so the probe-count graph is made from a
// raw log. 0 for hand-in. Compile-time only: `make EFFECT_PROBE_LOG=1` builds
// the measuring kernel (run make clean before and after).
#ifndef EFFECT_PROBE_LOG
#define EFFECT_PROBE_LOG 0
#endif

// ---- One on-disk table entry -------------------------------------------
// 16 bytes, so 64 entries fit in one 1024-byte block.
// tag == 0 means "empty slot"; otherwise tag is a non-zero fingerprint
// of (op, path, payload) used to detect a reused key.
struct effent {
  uint64 key;
  int    result;
  uint   tag;
};

#define EPB             (BSIZE / sizeof(struct effent)) // entries per block
#define EFFECT_NENTRIES (EFFECT_NBLOCKS * EPB)          // total slots in table

#endif
