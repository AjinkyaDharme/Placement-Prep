/* User Functions Test */

/* This tests whether the user functions are implemented correctly. */

#include "types.h"
#include "user.h"
#include "fcntl.h"
#include <stddef.h>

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

  int pid = thread_create(fn, &fd);

  int join_pid = thread_join(pid);

  if (x < 2) {
    printf(fd, "[main] failed: x < 2\n");
    exit();
  }

  if (join_pid != pid) {
    printf(fd, "[main] failed: thread_join returned a different thread id\n");
    exit();
  }

  printf(fd, "[main] thread_join working\n");
  while(1) sleep(1);
}
