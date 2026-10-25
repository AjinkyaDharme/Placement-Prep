/* Join Test */

/* The child thread increments x and exits when x > 2.
 * Parent thread waits for the child thread to exit and checks if x >= 2. */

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
  int fd = *(int*)arg;
  while (x < 2) {
    x++;
    printf(fd, "[fn] updated x to %d\n", x);
    sleep(10);
  }
  exit();
}

int
main(void)
{
  mknod("console", 1, 1);
  int fd = open("console", O_RDWR);
  
  int pid = clone(fn, &fd, stack);
  
  int join_pid = join(pid);

  if (join_pid < 0) {
    printf(fd, "[main] failed: join returned an error code\n");
    exit();
  }

  if (x != 2) {
    printf(fd, "[main] failed: x != 2\n");
    exit();
  }

  if (join_pid != pid) {
    printf(fd, "[main] failed: join returned a different thread id\n");
    exit();
  }

  printf(fd, "[main] join working\n");
  while(1) sleep(1);
}
