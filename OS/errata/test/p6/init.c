/* Guard Page Test*/

/* This tests whether the guard pages are implemented correctly. */

#include "types.h"
#include "stat.h"
#include "user.h"
#include "fcntl.h"
#include <stddef.h>

void
recursive_fn(int fd, int depth)
{
    volatile char data[4000]; // data block
    char b[] = "[fn] allocated data block\n";
    write(fd, b, strlen(b));
    if (depth < 2) recursive_fn(fd, depth + 1);
    else while(1) sleep(1);
    
    data[0] = 0; // to prevent optimizations
    if (data[0] != 0) return; // to avoid variable not accessed
}

void
fn(void *arg)
{
    int fd = *(int*)arg;
    recursive_fn(fd, 1);
    exit();
}

int
main(void)
{
    mknod("console", 1, 1);
    int fd = open("console", O_RDWR);

    int pid = thread_create(fn, &fd);

    thread_join(pid); 
    char b[] = "[main] thread exited\n";
    write(fd, b, strlen(b));
    while(1) sleep(1);
}
