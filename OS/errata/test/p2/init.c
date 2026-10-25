/* Address Space Test */

/* The child thread increments x, and the parent process checks if x > 0. 
  This checks if both child and parent share the same address space. */

#include "types.h"
#include "user.h"
#include "fcntl.h"
#include <stddef.h>

// page aligned stack
char stack[8192] __attribute__((aligned(4096)));
int x = 0;

void
fn(void *arg)
{
  x++;
  int fd = open("console", O_RDWR);
  char b[] = "[fn] updated x\n";
  write(fd, b, strlen(b));
  while(1) sleep(1);
}

int
main(void)
{
  mknod("console", 1, 1);
  int fd = open("console", O_RDWR);

  int pid = clone(fn, NULL, stack);

  if (pid < 0) {
    char b[] = "[main] failed: clone returned an error code\n";
    write(fd, b, strlen(b));
    exit();
  }

  while (x == 0)
    sleep(1);

  char b[] = "[main] clone working\n";
  write(fd, b, strlen(b));
  while(1) sleep(1);
}
