/* Start Function Test */

/* Tests whether the child thread (or process) jumps into the function */

#include "types.h"
#include "user.h"
#include "fcntl.h"
#include <stddef.h>

// page aligned stack
char stack[8192] __attribute__((aligned(4096)));

void
fn(void *arg)
{
  int fd = open("console", O_RDWR);
  char b[] = "[fn] Hello from fn\n";
  write(fd, b, strlen(b));
  while(1) sleep(1);
}

int
main(void)
{
  mknod("console", 1, 1);
  int fd = open("console", O_RDWR);

  clone(fn, NULL, stack);

  char b[] = "[main] Hello from main\n";
  write(fd, b, strlen(b));
  while(1) sleep(1);
}
