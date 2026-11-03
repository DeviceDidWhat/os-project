// effect.c -- exactly-once file effects across crashes.
//
// effect(key, op, path, buf, n):
//   * if `key` is already in the on-disk effect table, return the stored
//     result and change nothing;
//   * otherwise do the effect (APPEND or CREATE) and record (key, result)
//     in the table INSIDE THE SAME log transaction, so a crash can never
//     keep one without the other.
//
// The table lookup/insert and the real sys_effect come in later steps.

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

static int __attribute__((unused))
do_append(char *path, char *kbuf, int n)
{
  struct inode *ip;
  int written;

  if ((ip = namei(path)) == 0)
    return EFFECT_EINVAL;

  ilock(ip);
  if (ip->type != T_FILE) {
    iunlockput(ip);
    return EFFECT_EINVAL;
  }

  written = writei(ip, 0, (uint64)kbuf, ip->size, n);
  iunlockput(ip);
  return written;
}

static int __attribute__((unused))
do_create(char *path)
{
  char name[DIRSIZ];
  struct inode *dp, *ip;

  if ((dp = nameiparent(path, name)) == 0)
    return EFFECT_EINVAL;

  ilock(dp);
  if (dp->type != T_DIR || dp->nlink == 0) {
    iunlockput(dp);
    return EFFECT_EINVAL;
  }

  if ((ip = dirlookup(dp, name, 0)) != 0) {
    iput(ip);
    iunlockput(dp);
    return EFFECT_EINVAL;
  }

  if ((ip = ialloc(dp->dev, T_FILE)) == 0) {
    iunlockput(dp);
    return EFFECT_EINVAL;
  }

  ilock(ip);
  ip->nlink = 1;
  iupdate(ip);
  if (dirlink(dp, name, ip->inum) < 0) {
    ip->nlink = 0;
    iupdate(ip);
    iunlockput(ip);
    iunlockput(dp);
    return EFFECT_EINVAL;
  }

  iunlockput(ip);
  iunlockput(dp);
  return 0;
}

uint64
sys_effect(void)
{
  return 42;
}
