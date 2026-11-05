// effect.c -- exactly-once file effects across crashes.
//
// effect(key, op, path, buf, n):
//   * if `key` is already in the on-disk effect table, return the stored
//     result and change nothing;
//   * otherwise do the effect (APPEND or CREATE) and record (key, result)
//     in the table INSIDE THE SAME log transaction, so a crash can never
//     keep one without the other.
//
// The file holds the global lock, the slot hash, the request fingerprint, the
// on-disk table lookup/insert, the two file operations (do_append,
// do_create) and sys_effect, which ties them together.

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

// Parameter guards: a bad value in effect.h must fail the build, not panic
// at run time. The payload is copied into one kalloc() page. And one effect is
// ONE log transaction, which may dirty at most MAXOPBLOCKS distinct blocks:
// a payload that starts mid-block touches (MAXN-1)/BSIZE + 2 data blocks, plus
// the bitmap, an indirect block, the inode and the effect-table block.
_Static_assert(EFFECT_NBLOCKS >= 1, "EFFECT_NBLOCKS: the table needs a block");
_Static_assert(EFFECT_MAXN <= PGSIZE, "EFFECT_MAXN must fit in one kalloc page");
_Static_assert((EFFECT_MAXN - 1) / BSIZE + 2 + 4 <= MAXOPBLOCKS,
               "EFFECT_MAXN: one effect would exceed MAXOPBLOCKS blocks");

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
  // The kernel probes EFFECT_NBLOCKS blocks; mkfs reserved sb.neffect. If
  // they differ (effect.h changed without rebuilding fs.img) a lookup would
  // read, and an insert would overwrite, file data past the table.
  if (sb.neffect != EFFECT_NBLOCKS)
    panic("effectinit: fs.img table size != EFFECT_NBLOCKS (rebuild fs.img)");
}

// Take/release the lock around lookup + work + insert. `key` is unused with a
// single global lock; it keeps the signature ready for per-key locking.
static void
key_lock(uint64 key)
{
  if (EFFECT_USE_KEYLOCK)
    acquiresleep(&effectlock);
}

static void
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
static uint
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

// Measurement only (EFFECT_PROBE_LOG): report how many table slots one lookup
// examined. found: 1 = key found, 0 = absent, -1 = table full.
static void
probe_report(int probes, int found)
{
  if (EFFECT_PROBE_LOG)
    printk("PROBE n=%d found=%d\n", probes, found);
}

// Find `key` in the on-disk table by linear probing from slot_of(key).
// Returns 1 if found (entry copied to *out, its slot in *slot), 0 if absent
// (*slot = the first empty slot on the probe path, where it would go), or -1
// if the table is full and the key is not in it. A full table is detected
// here, before the caller does any work.
static int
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
      probe_report(i + 1, 0);
      return 0;
    }
    if (e->key == key) {
      *out = *e;
      brelse(bp);
      *slot = s;
      probe_report(i + 1, 1);
      return 1;
    }
    brelse(bp);
  }
  probe_report(EFFECT_NENTRIES, -1);
  return -1;
}

// Record (key, result, tag) in `slot` (from effect_lookup). Must run inside
// the caller's begin_op/end_op: log_write puts the table block in the same
// transaction as the file change, so both commit or neither does.
static void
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
static int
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
  // Disk full before the first byte: the file is unchanged, so this is a
  // failure (not recorded; a retry may succeed later), not a 0-byte success.
  // A short write (0 < written < n) did change the file and is the result.
  if (written == 0 && n > 0)
    return EFFECT_EINVAL;
  return written;
}

// CREATE an empty regular file; fails if the name already exists. Also runs
// inside the caller's transaction. sysfile.c's create() is static, so the
// part we need is rebuilt from the exported inode/directory functions.
static int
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

// effect(key, op, path, buf, n)  -- see the header comment above.
// Returns the effect's result (APPEND: bytes written, CREATE: 0), the stored
// result on a replay, or EFFECT_EINVAL / EFFECT_EFULL / EFFECT_ECONFLICT.
uint64
sys_effect(void)
{
  uint64 key, ubuf;
  int op, n, res, i;
  char path[MAXPATH];
  char *kbuf;
  struct effent e;
  uint slot, tag;

  // 64-bit key: argaddr, NEVER argint (argint keeps only 32 bits).
  argaddr(0, &key);
  argint(1, &op);
  if (argstr(2, path, MAXPATH) < 0)
    return EFFECT_EINVAL;
  argaddr(3, &ubuf);
  argint(4, &n);

  // Validate before any transaction: a bad request must change nothing.
  if (op == EFFECT_CREATE)
    n = 0;
  else if (op != EFFECT_APPEND || n < 0 || n > EFFECT_MAXN)
    return EFFECT_EINVAL;

  // Copy the payload into the kernel BEFORE starting the transaction: a bad
  // user pointer must fail here, not half-way through the effect.
  if ((kbuf = kalloc()) == 0)
    return EFFECT_EINVAL;
  if (n > 0 && either_copyin(kbuf, 1, ubuf, n) < 0) {
    kfree(kbuf);
    return EFFECT_EINVAL;
  }
  tag = fingerprint(op, path, kbuf, n);

  key_lock(key);
  begin_op(); // ONE transaction for the file change and the key record

  i = effect_lookup(key, &slot, &e);
  if (i == 1) { // already completed: replay
    if (e.tag == tag || EFFECT_CONFLICT_POLICY == 1)
      res = e.result;
    else
      res = EFFECT_ECONFLICT;
  } else if (i < 0) { // table full: refuse BEFORE doing any work
    res = EFFECT_EFULL;
  } else {
    for (int y = 0; y < EFFECT_RACE_YIELDS; y++)
      yield(); // debug only: widen the lookup-to-insert window
    if (op == EFFECT_APPEND)
      res = do_append(path, kbuf, n); // the effect itself
    else
      res = do_create(path);
    if (EFFECT_SPLIT_TXN) {
      // Negative control: the forbidden shortcut. The file change commits
      // here on its own; a crash before the insert below then replays it.
      end_op();
      begin_op();
    }
    if (res >= 0 || EFFECT_RECORD_FAILURES)
      effect_insert(slot, key, res, tag); // and the record of it
  }

  end_op(); // both become durable here, or neither does
  key_unlock(key);
  kfree(kbuf);
  // Simulated crash AFTER the effect is durable but BEFORE the caller sees
  // the reply: the original "lost reply" story.
  crash_tick("after end_op: done, but reply lost");
  return res;
}
