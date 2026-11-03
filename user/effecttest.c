// effecttest.c -- user-level tests for effect() and crashat().
//
// Sub-commands used by the crash harness (crashtest.sh):
//   effecttest crash N [create]   boot 1: arm a crash at tick N, run the effect
//   effecttest replay [create]    boot 2: replay the same effect, print the outcome
// The harness greps the NOCRASH / REPLAY lines, so keep their wording.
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
    printf("usage: effecttest crash N [create] | replay [create]\n");
    exit(1);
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

  printf("usage: effecttest crash N [create] | replay [create]\n");
  exit(1);
}
