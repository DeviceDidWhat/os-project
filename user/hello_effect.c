// hello_effect.c -- the smallest demonstration of effect(): append one byte
// to x.txt with a fixed key, then repeat the identical request.
//   first  = bytes appended (1)
//   replay = the stored result of the first call; x.txt does not grow again
#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/fcntl.h"
#include "kernel/fs.h"
#include "kernel/effect.h"
#include "user/user.h"

int
main(void)
{
  int fd = open("x.txt", O_CREATE | O_RDWR);
  struct stat st;
  int first, replay;

  if (fd < 0) {
    printf("hello_effect: cannot create x.txt\n");
    exit(1);
  }
  close(fd);
  first = effect(0x123456789ULL, EFFECT_APPEND, "x.txt", "a", 1);
  replay = effect(0x123456789ULL, EFFECT_APPEND, "x.txt", "a", 1);
  stat("x.txt", &st);
  printf("first=%d replay=%d size=%d\n", first, replay, (int)st.size);
  exit(0);
}
