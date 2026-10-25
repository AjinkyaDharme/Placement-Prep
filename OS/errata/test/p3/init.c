/* Stack Init Test */

/* This checks whether the stack is correctly set up for the child thread.
  The function should be able to read the arguments passed to it. */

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
  int *args = (int*)arg;
  int fd = args[0];
  x = args[1] + 1;
  char b[] = "[fn] updated x\n";
  write(fd, b, strlen(b));
  exit();
}

int
main(void)
{
  mknod("console", 1, 1);
  int fd = open("console", O_RDWR);
  int y = 10;

  int args[2];
  args[0] = fd;
  args[1] = y;

  int pid = clone(fn, (void*)args, stack);

  if (pid < 0) {
    char b[] = "[main] failed: clone returned an error code\n";
    write(fd, b, strlen(b));
    exit();
  }

  while (x != y + 1)
    sleep(1);

  char b[] = "[main] clone working\n";
  write(fd, b, strlen(b));
  while(1) sleep(1);
}
