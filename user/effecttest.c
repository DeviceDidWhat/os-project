// effecttest.c -- user-level tests for effect() and crashat().
//
// Sub-commands used by the crash harness (crashtest.sh):
//   effecttest crash N [create]   boot 1: arm a crash at tick N, run the effect
//   effecttest replay [create]    boot 2: replay the same effect, print the outcome
//   effecttest race               4 processes, one key: prints RACE count=<n>
//   effecttest mix                effect() from 3 processes while a 4th does ordinary
//                                 writes (run with -smp 3): prints MIX size=.. expected=..
//   effecttest cost               disk writes: write() vs effect() vs replay
//   effecttest probes [seed]      slots examined per absent-key lookup vs load
//                                 (needs the kernel built with EFFECT_PROBE_LOG=1)
//   effecttest timing             ticks for 50 writes / 50 effects / replays
//   effecttest nospace            APPEND with the disk full fails and is not
//                                 recorded; the same key succeeds once space is freed
// The harness greps the NOCRASH / REPLAY lines, so keep their wording.
//
// The full and edges tests consume effect-table slots and nospace fills the
// disk, so run each on a fresh disk image (copy fs.img between tests).
#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/fcntl.h"
#include "kernel/fs.h"
#include "kernel/effect.h"
#include "user/user.h"

#define KEY     0xC0FFEE0012345678ULL
#define PAYLOAD "HELLO;"
#define PLEN    6
#define TARGET  "log.txt" // file that APPEND writes to
#define NEWFILE "new.txt" // file that CREATE makes

// How many times `pat` occurs in the file at `path`; -1 if it cannot be opened.
static int
count(char *path, char *pat)
{
  char buf[512];
  static char all[8192];
  int fd, n, i, c = 0, total = 0, plen = strlen(pat);

  if ((fd = open(path, O_RDONLY)) < 0)
    return -1;
  while ((n = read(fd, buf, sizeof buf)) > 0 && total + n < sizeof all) {
    memmove(all + total, buf, n);
    total += n;
  }
  close(fd);
  for (i = 0; i + plen <= total; i++)
    if (memcmp(all + i, pat, plen) == 0)
      c++;
  return c;
}

// Size of the file at `path`, or -1 if it does not exist.
static int
fsize(char *path)
{
  struct stat st;

  if (stat(path, &st) < 0)
    return -1;
  return st.size;
}

// Create an empty file (or empty an existing one).
static void
touch(char *path)
{
  int fd = open(path, O_CREATE | O_TRUNC | O_RDWR);

  if (fd >= 0)
    close(fd);
}

// Disk writes commit() has made so far. crashat(0) also disarms any crash,
// which is what we want while measuring.
static int
writes(void)
{
  return crashat(0);
}

// Payload buffer for the measurements (EFFECT_MAXN is the largest accepted).
static char payload[EFFECT_MAXN];

// Next pseudo-random 64-bit key (an LCG; the slot hash mixes the bits again).
static uint64
nextkey(uint64 *state)
{
  *state = *state * 6364136223846793005ULL + 1442695040888963407ULL;
  return *state;
}

int
main(int argc, char *argv[])
{
  int r;

  if (argc < 2) {
    printf("usage: effecttest crash N [create] | replay [create] | race | mix | cost | probes [seed] | timing | bigkey | conflict | full | create | edges | nospace\n");
    exit(1);
  }

  if (strcmp(argv[1], "bigkey") == 0) {
    uint64 key1 = 0x100000001ULL, key2 = 0x200000001ULL;
    touch("bigkey.txt");
    r = effect(key1, EFFECT_APPEND, "bigkey.txt", "X", 1);
    int r2 = effect(key2, EFFECT_APPEND, "bigkey.txt", "X", 1);
    printf("BIGKEY a=%d b=%d count=%d\n", r, r2, count("bigkey.txt", "X"));
    exit(0);
  }

  if (strcmp(argv[1], "conflict") == 0) {
    touch("conflict.txt");
    r = effect(77, EFFECT_APPEND, "conflict.txt", "AAA", 3);
    int r2 = effect(77, EFFECT_APPEND, "conflict.txt", "BBB", 3);
    printf("CONFLICT first=%d second=%d A=%d B=%d\n", r, r2,
           count("conflict.txt", "AAA"), count("conflict.txt", "BBB"));
    exit(0);
  }

  if (strcmp(argv[1], "full") == 0) {
    int accepted = 0, before, after, refused;
    uint64 key = 0x600000000ULL;

    touch("full.txt");
    for (;;) {
      r = effect(key + accepted, EFFECT_APPEND, "full.txt", "F", 1);
      if (r == EFFECT_EFULL)
        break;
      if (r < 0) { // some other failure: do not loop forever
        printf("FULL unexpected r=%d after %d entries\n", r, accepted);
        exit(1);
      }
      accepted++;
    }
    before = fsize("full.txt");
    refused = effect(key + accepted, EFFECT_APPEND, "full.txt", "F", 1);
    after = fsize("full.txt");
    r = effect(key, EFFECT_APPEND, "full.txt", "F", 1);
    printf("FULL after %d entries: r=%d size %d->%d replay=%d\n",
           accepted, refused, before, after, r);
    exit(0);
  }

  if (strcmp(argv[1], "create") == 0) {
    r = effect(101, EFFECT_CREATE, "create.txt", 0, 0);
    int r2 = effect(101, EFFECT_CREATE, "create.txt", 0, 0);
    int r3 = effect(102, EFFECT_CREATE, "create.txt", 0, 0);
    printf("CREATE first=%d replay=%d newkey-same-name=%d\n", r, r2, r3);
    exit(0);
  }

  if (strcmp(argv[1], "edges") == 0) {
    touch("edges.txt");
    r = effect(0, EFFECT_APPEND, "edges.txt", "E", 1);
    int r2 = r;
    r = effect(0, EFFECT_APPEND, "edges.txt", "E", 1);
    printf("EDGES key0-first=%d key0-replay=%d count=%d\n",
           r2, r, count("edges.txt", "E"));
    r = effect(1, 9, "edges.txt", "E", 1);
    printf("EDGES bad-op=%d\n", r);
    r = effect(2, EFFECT_APPEND, "edges.txt", "E", -1);
    printf("EDGES negative-n=%d\n", r);
    r = effect(3, EFFECT_APPEND, "edges.txt", "E", EFFECT_MAXN + 1);
    printf("EDGES large-n=%d\n", r);
    r = effect(4, EFFECT_APPEND, "edges.txt", (char *)0xFFFFFFFF0ULL, 1);
    printf("EDGES bad-buf=%d\n", r);
    r = effect(5, EFFECT_APPEND, (char *)0xFFFFFFFF0ULL, "E", 1);
    printf("EDGES bad-path=%d\n", r);
    r = effect(6, EFFECT_APPEND, "/", "E", 1);
    printf("EDGES directory=%d\n", r);
    // A failure changes nothing and is not recorded, so the same key can
    // succeed later: append to a missing file, create the file, retry.
    r = effect(7, EFFECT_APPEND, "edges2.txt", "E", 1);
    touch("edges2.txt");
    r2 = effect(7, EFFECT_APPEND, "edges2.txt", "E", 1);
    printf("EDGES fail-then-succeed=%d,%d count=%d\n", r, r2, count("edges2.txt", "E"));
    // Key 0 was an APPEND above; the same key with another op is a conflict.
    r = effect(0, EFFECT_CREATE, "edges.txt", 0, 0);
    printf("EDGES op-changed=%d\n", r);
    exit(0);
  }

  if (strcmp(argv[1], "nospace") == 0) { // APPEND when the disk is full
    static char fill[BSIZE];
    char name[] = "fill0";
    int fd, i, before, blocks = 0, full, retry, replay;

    touch("nospace.txt"); // made first: its directory entry needs no new block later
    memset(fill, 'f', sizeof fill);
    for (i = 0; i < 9; i++) { // a file holds at most MAXFILE blocks: use several
      name[4] = '0' + i;
      if ((fd = open(name, O_CREATE | O_RDWR)) < 0)
        break;
      before = blocks;
      while (write(fd, fill, sizeof fill) == sizeof fill)
        blocks++;
      close(fd);
      if (blocks == before) // not one more block fitted: the disk is full
        break;
    }
    // No free block: writei writes 0 bytes. That must be a failure, and it
    // must not be recorded, or the key would answer 0 forever.
    full = effect(0x5AFEULL, EFFECT_APPEND, "nospace.txt", "Z", 1);
    unlink("fill0"); // free some blocks
    retry = effect(0x5AFEULL, EFFECT_APPEND, "nospace.txt", "Z", 1);
    replay = effect(0x5AFEULL, EFFECT_APPEND, "nospace.txt", "Z", 1);
    printf("NOSPACE filled=%d full=%d retry=%d replay=%d count=%d\n", blocks,
           full, retry, replay, count("nospace.txt", "Z"));
    exit(0);
  }

  if (strcmp(argv[1], "crash") == 0) { // boot 1 of a crash run
    int create = argc > 3 && strcmp(argv[3], "create") == 0;

    if (argc < 3) {
      printf("usage: effecttest crash N [create]\n");
      exit(1);
    }
    // The target file is made and its transaction committed BEFORE arming,
    // so the only transaction counted is the effect's.
    if (!create)
      touch(TARGET);
    crashat(atoi(argv[2]));
    if (create)
      r = effect(KEY, EFFECT_CREATE, NEWFILE, 0, 0);
    else
      r = effect(KEY, EFFECT_APPEND, TARGET, PAYLOAD, PLEN);
    crashat(0);
    printf("NOCRASH r=%d\n", r); // N was larger than the number of ticks
    exit(0);
  }

  if (strcmp(argv[1], "replay") == 0) { // boot 2 of a crash run
    if (argc > 2 && strcmp(argv[2], "create") == 0) {
      r = effect(KEY, EFFECT_CREATE, NEWFILE, 0, 0);
      printf("REPLAY r=%d exists=%d\n", r, fsize(NEWFILE) >= 0);
    } else {
      r = effect(KEY, EFFECT_APPEND, TARGET, PAYLOAD, PLEN);
      printf("REPLAY r=%d count=%d\n", r, count(TARGET, PAYLOAD));
    }
    exit(0);
  }

  if (strcmp(argv[1], "cost") == 0) { // disk writes per call (W(k) = 2k + 2)
    static int sizes[] = {1, EFFECT_MAXN / 16, EFFECT_MAXN / 4,
                          EFFECT_MAXN / 2, EFFECT_MAXN};
    char pname[] = "costp0", ename[] = "coste0";
    int i, n, w0, plain, eff, rep, fd;

    memset(payload, 'C', sizeof payload);
    // A fresh EMPTY target file each time, so every call allocates exactly
    // one data block: k = 3 blocks (bitmap, data, inode) for a plain write,
    // k = 4 with the table block for an effect. Creating the file is done
    // (and committed) BEFORE the first reading, so it is not counted.
    for (i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
      n = sizes[i];
      pname[5] = ename[5] = '0' + i;
      fd = open(pname, O_CREATE | O_RDWR);
      w0 = writes();
      write(fd, payload, n);
      plain = writes() - w0;
      close(fd);

      touch(ename);
      w0 = writes();
      effect(KEY + n, EFFECT_APPEND, ename, payload, n);
      eff = writes() - w0;
      w0 = writes();
      effect(KEY + n, EFFECT_APPEND, ename, payload, n); // same key: replay
      rep = writes() - w0;
      printf("COST n=%d plain=%d effect=%d replay=%d\n", n, plain, eff, rep);
    }

    // Same comparison when no block is allocated (the file already holds one
    // byte, so the next byte lands in the same data block): k = 2 and 3.
    fd = open("costx1", O_CREATE | O_RDWR);
    write(fd, payload, 1);
    w0 = writes();
    write(fd, payload, 1);
    plain = writes() - w0;
    close(fd);
    touch("costx2");
    effect(KEY + 7000, EFFECT_APPEND, "costx2", payload, 1);
    w0 = writes();
    effect(KEY + 7001, EFFECT_APPEND, "costx2", payload, 1);
    eff = writes() - w0;
    printf("COSTEXIST n=1 plain=%d effect=%d\n", plain, eff);

    // A maximum-payload append that starts mid-block spans two data blocks and
    // allocates one: k = 4 and 5.
    fd = open("costy1", O_CREATE | O_RDWR);
    write(fd, payload, 1);
    w0 = writes();
    write(fd, payload, EFFECT_MAXN);
    plain = writes() - w0;
    close(fd);
    touch("costy2");
    effect(KEY + 7002, EFFECT_APPEND, "costy2", payload, 1);
    w0 = writes();
    effect(KEY + 7003, EFFECT_APPEND, "costy2", payload, EFFECT_MAXN);
    eff = writes() - w0;
    printf("COSTSPAN n=%d plain=%d effect=%d\n", EFFECT_MAXN, plain, eff);
    exit(0);
  }

  if (strcmp(argv[1], "probes") == 0) { // slots examined vs table load
    // Insert random keys into the table and, every STEP entries, look up M
    // keys that are NOT in it. Those lookups are APPENDs to a missing file:
    // the lookup runs (and the kernel logs its probe count), the work fails,
    // and a failure is not recorded, so the table does not change. The
    // kernel prints one PROBE line per lookup; the parser keeps only the
    // lines between LOAD and ENDLOAD.
    enum { STEP = 4, M = 100 };
    uint64 state = (argc > 2 ? atoi(argv[2]) : 1) * 0x9E3779B97F4A7C15ULL;
    int inserted = 0, q;

    touch("probe.txt");
    for (;;) {
      if (inserted % STEP == 0) {
        printf("LOAD c=%d n=%d\n", inserted, (int)EFFECT_NENTRIES);
        for (q = 0; q < M; q++)
          effect(nextkey(&state), EFFECT_APPEND, "nofile", "x", 1);
        printf("ENDLOAD c=%d\n", inserted);
      }
      if (inserted >= (int)EFFECT_NENTRIES - 2) // stop before the table is full
        break;
      if ((r = effect(nextkey(&state), EFFECT_APPEND, "probe.txt", "x", 1)) < 0) {
        printf("PROBES unexpected r=%d after %d entries\n", r, inserted);
        exit(1);
      }
      inserted++;
    }
    printf("PROBES done entries=%d\n", inserted);
    exit(0);
  }

  if (strcmp(argv[1], "timing") == 0) { // coarse: 1 tick is a timer interrupt
    enum { NOPS = 50, REPS = 100 };
    uint64 state = 99;
    uint64 keys[NOPS];
    int i, j, t0, t1, t2, t3, fd;

    for (i = 0; i < NOPS; i++)
      keys[i] = nextkey(&state);
    touch("timep.txt");
    touch("timee.txt");
    fd = open("timep.txt", O_RDWR);
    t0 = uptime();
    for (i = 0; i < NOPS; i++)
      write(fd, "x", 1);
    t1 = uptime();
    close(fd);
    for (i = 0; i < NOPS; i++)
      effect(keys[i], EFFECT_APPEND, "timee.txt", "x", 1);
    t2 = uptime();
    for (j = 0; j < REPS; j++)
      for (i = 0; i < NOPS; i++)
        effect(keys[i], EFFECT_APPEND, "timee.txt", "x", 1); // replays
    t3 = uptime();
    printf("TIME ops=%d plain=%d effect=%d replay=%d (ticks; replay is %d x %d calls)\n",
           NOPS, t1 - t0, t2 - t1, t3 - t2, REPS, NOPS);
    exit(0);
  }

  if (strcmp(argv[1], "mix") == 0) { // effects alongside ordinary file writes
    // Three processes append with distinct keys while a fourth does ordinary
    // write() calls (many log transactions that share commits with ours).
    // Nothing may panic, every effect must land once, and replaying every key
    // afterwards must change nothing.
    enum { KIDS = 3, PER = 12, NOISE = 40 };
    int i, j, pid, fd, size, noise, replays_ok = 1;

    touch("mix.txt");
    touch("noise.txt");
    memset(payload, 'N', 512);
    for (i = 0; i <= KIDS; i++) {
      pid = fork();
      if (pid < 0) {
        printf("MIX fork failed\n");
        exit(1);
      }
      if (pid == 0) {
        if (i < KIDS) {
          for (j = 0; j < PER; j++)
            effect(0x7000ULL + i * 100 + j, EFFECT_APPEND, "mix.txt", "k", 1);
        } else {
          fd = open("noise.txt", O_RDWR);
          for (j = 0; j < NOISE; j++)
            write(fd, payload, 512);
          close(fd);
        }
        exit(0);
      }
    }
    for (i = 0; i <= KIDS; i++)
      wait(0);
    size = fsize("mix.txt");
    noise = fsize("noise.txt");
    for (i = 0; i < KIDS; i++)
      for (j = 0; j < PER; j++)
        if (effect(0x7000ULL + i * 100 + j, EFFECT_APPEND, "mix.txt", "k", 1) != 1)
          replays_ok = 0;
    printf("MIX size=%d expected=%d noise=%d expected=%d replays_ok=%d size_after=%d\n",
           size, KIDS * PER, noise, NOISE * 512, replays_ok, fsize("mix.txt"));
    exit(0);
  }

  if (strcmp(argv[1], "race") == 0) { // same key from 4 processes at once
    int i, pid;

    touch("race.txt"); // setup commits before any child starts
    for (i = 0; i < 4; i++) {
      pid = fork();
      if (pid < 0) {
        printf("RACE fork failed\n");
        exit(1);
      }
      if (pid == 0) {
        effect(0xABCDULL, EFFECT_APPEND, "race.txt", "X", 1);
        exit(0);
      }
    }
    for (i = 0; i < 4; i++)
      wait(0);
    printf("RACE count=%d\n", count("race.txt", "X")); // exactly-once: 1
    exit(0);
  }

  printf("usage: effecttest crash N [create] | replay [create] | race | mix | cost | probes [seed] | timing | bigkey | conflict | full | create | edges | nospace\n");
  exit(1);
}
