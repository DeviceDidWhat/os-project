#include "kernel/types.h"
#include "user/user.h"

int
main(void)
{
  printf("%d\n", effect(0x123456789ULL, 1, "x", "a", 1));
  exit(0);
}
