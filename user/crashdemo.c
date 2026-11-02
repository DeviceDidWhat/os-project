#include "kernel/types.h"
#include "kernel/fcntl.h"
#include "user/user.h"

int
main(int argc, char *argv[])
{
  int fd, before, after, arm = 0, armed = 0;

  if (argc == 3 && strcmp(argv[1], "arm") == 0) {
    arm = atoi(argv[2]);
    armed = 1;
  } else if (argc != 1) {
    printf("usage: crashdemo [arm N]\n");
    exit(1);
  }

  fd = open("crashdemo.data", O_CREATE | O_TRUNC | O_RDWR);
  if (fd < 0) {
    printf("crashdemo: cannot create file\n");
    exit(1);
  }

  if (armed)
    crashat(arm);
  else
    before = crashat(0);

  if (write(fd, "123456", 6) != 6) {
    printf("crashdemo: write failed\n");
    close(fd);
    exit(1);
  }

  if (!armed) {
    after = crashat(0);
    printf("disk writes for 6-byte write: %d\n", after - before);
  }

  close(fd);
  exit(0);
}
