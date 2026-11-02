// effect.c -- exactly-once file effects across crashes.
//
// effect(key, op, path, buf, n):
//   * if `key` is already in the on-disk effect table, return the stored
//     result and change nothing;
//   * otherwise do the effect (APPEND or CREATE) and record (key, result)
//     in the table INSIDE THE SAME log transaction, so a crash can never
//     keep one without the other.
//
// This file so far holds the helpers that need no disk access: the global
// lock, the slot hash and the request fingerprint. The table lookup/insert
// and the real sys_effect come in later steps.

#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "param.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "fs.h"
#include "buf.h"
#include "file.h"
#include "stat.h"
#include "effect.h"

// One sleep-lock serialises effect() calls. That is the simplest correct
// key_lock(): two callers with the SAME key can never both miss the table.
// (A sleep-lock, not a spin-lock, because we sleep on disk I/O while
// holding it.)
static struct sleeplock effectlock;

void
effectinit(void)
{
  initsleeplock(&effectlock, "effect");
  if (sizeof(struct effent) != 16)
    panic("effectinit: struct effent must be 16 bytes");
}

// The helpers below are not called yet (sys_effect is still a stub), so they
// carry `unused` to satisfy -Werror. Remove it when they get their callers.

// Take/release the lock around lookup + work + insert. `key` is unused with a
// single global lock; it keeps the signature ready for per-key locking.
static void __attribute__((unused))
key_lock(uint64 key)
{
  if (EFFECT_USE_KEYLOCK)
    acquiresleep(&effectlock);
}

static void __attribute__((unused))
key_unlock(uint64 key)
{
  if (EFFECT_USE_KEYLOCK)
    releasesleep(&effectlock);
}

// Spread keys over the table: mix the bits (MurmurHash3 finalizer) so keys
// that differ only in their high bits do not all land in the same slot.
// Collisions are still possible; linear probing handles them.
static uint __attribute__((unused))
slot_of(uint64 key)
{
  key ^= key >> 33;
  key *= 0xff51afd7ed558ccdULL;
  key ^= key >> 33;
  return key % EFFECT_NENTRIES;
}

// 32-bit FNV-1a fingerprint of the request (op, path, payload). Never 0,
// because tag == 0 marks an empty table slot.
static uint __attribute__((unused))
fingerprint(int op, char *path, char *buf, int n)
{
  uint h = 2166136261u;
  int i;

  h = (h ^ (uint)op) * 16777619u;
  for (i = 0; path[i]; i++)
    h = (h ^ (uchar)path[i]) * 16777619u;
  h = (h ^ 0xff) * 16777619u; // separator: "ab"+"c" differs from "a"+"bc"
  for (i = 0; i < n; i++)
    h = (h ^ (uchar)buf[i]) * 16777619u;
  return h ? h : 1;
}

uint64
sys_effect(void)
{
  return 42;
}
