// effect.c -- exactly-once file effects across crashes.
//
// effect(key, op, path, buf, n):
//   * if `key` is already in the on-disk effect table, return the stored
//     result and change nothing;
//   * otherwise do the effect (APPEND or CREATE) and record (key, result)
//     in the table INSIDE THE SAME log transaction, so a crash can never
//     keep one without the other.
//
// This file so far holds the global lock, the slot hash, the request
// fingerprint, the on-disk table lookup/insert and the two file operations
// (do_append, do_create). The real sys_effect comes in a later step.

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

extern struct superblock sb; // defined in fs.c; gives effectstart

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
static uint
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

// Find `key` in the on-disk table by linear probing from slot_of(key).
// Returns 1 if found (entry copied to *out, its slot in *slot), 0 if absent
// (*slot = the first empty slot on the probe path, where it would go), or -1
// if the table is full and the key is not in it. A full table is detected
// here, before the caller does any work.
static int __attribute__((unused))
effect_lookup(uint64 key, uint *slot, struct effent *out)
{
  uint start = slot_of(key);
  uint i, s;
  struct buf *bp;
  struct effent *e;

  for (i = 0; i < EFFECT_NENTRIES; i++) {
    s = (start + i) % EFFECT_NENTRIES;
    bp = bread(ROOTDEV, sb.effectstart + s / EPB);
    e = (struct effent *)bp->data + s % EPB;
    if (e->tag == 0) { // empty slot: key cannot be further along the chain
      brelse(bp);
      *slot = s;
      return 0;
    }
    if (e->key == key) {
      *out = *e;
      brelse(bp);
      *slot = s;
      return 1;
    }
    brelse(bp);
  }
  return -1;
}

// Record (key, result, tag) in `slot` (from effect_lookup). Must run inside
// the caller's begin_op/end_op: log_write puts the table block in the same
// transaction as the file change, so both commit or neither does.
static void __attribute__((unused))
effect_insert(uint slot, uint64 key, int result, uint tag)
{
  struct buf *bp;
  struct effent *e;

  bp = bread(ROOTDEV, sb.effectstart + slot / EPB);
  e = (struct effent *)bp->data + slot % EPB;
  e->key = key;
  e->result = result;
  e->tag = tag;
  log_write(bp);
  brelse(bp);
}

// APPEND n bytes from kernel buffer kbuf to the end of an existing regular
// file. Runs inside the caller's begin_op/end_op: it never opens a
// transaction of its own and never calls filewrite (which splits big writes
// into separate transactions and would break all-or-nothing).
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

  // 0 = the source address is a kernel address (kbuf), not a user one.
  written = writei(ip, 0, (uint64)kbuf, ip->size, n);
  iunlockput(ip);
  return written;
}

// CREATE an empty regular file; fails if the name already exists. Also runs
// inside the caller's transaction. sysfile.c's create() is static, so the
// part we need is rebuilt from the exported inode/directory functions.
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

  if ((ip = dirlookup(dp, name, 0)) != 0) { // name already exists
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
    ip->nlink = 0; // undo: the inode is freed by iunlockput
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
