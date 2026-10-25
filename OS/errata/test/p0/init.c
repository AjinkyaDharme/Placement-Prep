/* Compilation Test */

/* Tests whether the code compiles */

#include "types.h"
#include "user.h"
#include "fcntl.h"

int
main(void)
{
  mknod("console", 1, 1);
  int fd = open("console", O_RDWR);
  printf(fd, "[main] Hello COL331!\n");
  while(1) sleep(1);
}
