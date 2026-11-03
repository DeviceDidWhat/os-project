// effecttest.c -- user-level tests for effect() and crashat().
//
// Sub-commands used by the crash harness (crashtest.sh):
//   effecttest crash N [create]   boot 1: arm a crash at tick N, run the effect
//   effecttest replay [create]    boot 2: replay the same effect, print the outcome
//   effecttest race               4 processes, one key: prints RACE count=<n>
// The harness greps the NOCRASH / REPLAY lines, so keep their wording.
//
// The full and edges tests consume effect-table slots, so run each on a fresh
// disk image (copy fs.img between tests).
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

int
main(int argc, char *argv[])
{
  int r;

  if (argc < 2) {
    printf("usage: effecttest crash N [create] | replay [create] | race | bigkey | conflict | full | create | edges\n");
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

  printf("usage: effecttest crash N [create] | replay [create] | race | bigkey | conflict | full | create | edges\n");
  exit(1);
}
