# Errata Lab Exam: Threads in xv6

In this lab, we will implement threads. Primarily, threads differ from processes
in that two threads share the same address space i.e., they have the same page
table. But, just like different processes, different threads have independent
registers including `eip` and require their own stacks.  The figure below from
OSTEP book shows the address space of a multi-threaded program. 

<p align="center"><img src="./thread_addr_space.png" width="75%"></p>

We will implement threads in xv6 in 6 parts. We will reuse existing process
management mechanisms like starting and waiting on processes to support threading.

| Parts     | Description                                                          | Marks |
| --------- | -------------------------------------------------------------------- | ----- |
| P1        | `clone` system call to start a user-defined function in a new thread | 1     |
| P2        | Share address space with the main thread                             | 0.5   |
| P3        | Pass arguments to the child thread's function                        | 1     |
| P4        | `join` system call to wait for the new thread to exit                | 0.5   |
| P5        | User-level threading library to manage thread stacks                 | 0.5   |
| P6        | Prevent stack overflows in child threads                             | 1.5   |
| **Total** |                                                                      | **5** |

## Setting up your environment

1. Download [starter code](https://moodlenew.iitd.ac.in/pluginfile.php/125472/mod_assign/introattachment/0/starter_code.tar.gz?forcedownload=1).
Run `tar xzvf starter_code.tar.gz` to extract it.

2. During the exam, you can test individual parts. For example, 
   * `bash test.sh p1,p5` tests parts 1 and 5. 
   * `bash test.sh all` tests all parts.

3. The test for each part is present in the respective `test/p?` folder. Each
such folder contains:
   * an `init.c` file that is placed in your OS by our testing script;
   * a `main.out` file which contains the expected output from the main thread;
   * an `fn.out` file which contains the expected output from the new thread; and
   * an optional `error.out` file which contains the expected error messages.

4. When `test.sh` is run, it puts the logs in `test/run` folder.

5. Now, please run `bash test.sh p0` before proceeding to ensure that your
environment is setup properly.

## Part 1: `clone` system call to start a user-defined function in a new thread

In this part, we create a `clone` system call to spawn a child thread:
```c
int clone(void(*fn)(void*), void* arg, void* stack)
```

This system call takes three arguments:
* `fn`: the function to run in the new thread,
* `arg`: an argument that has to be passed to the function, and
* `stack`: the stack that will be used by the new thread.

For example, `test/p1/init.c` calls this `clone` system call to run `fn`.

```c
// page aligned stack
char stack[8192] __attribute__((aligned(4096)));

void fn(void *arg) {
  int fd = open("console", O_RDWR);
  char b[] = "[fn] Hello from fn\n";
  write(fd, b, strlen(b));
  while(1);
}

int main(void) {
  ..
  clone(fn, NULL, stack);
  ..
}
```

In `proc.c`, you will find a new function `clone`. Currently, it has the exact
same functionality as `fork`. Change the trapframe appropriately so that the
child "process" (which we will start calling child thread) jumps to `fn`.

> Note that you need not handle the `arg` and the `stack` in the implementation of
> `clone` yet.

## Part 2: Share address space with the main thread

In `clone`, instead of allocating a new page directory, set the `pgdir` of the
child thread to that of the main thread. This shares the address space between
the child thread and the main thread.

Because we are sharing the address space, we now need to be careful and separate
the stacks for the main thread and the child thread (refer to the figure above
from the OSTEP book). To do so, you can update the child thread trap frame's
`esp` and `ebp` registers to the top of the user-provided stack.

`test/p2/init.c` checks that the main thread and the child thread are indeed 
sharing the address space. In the test, the child thread increments a global
variable `x`. The main thread checks that value of `x` gets updated.

```c
// page aligned stack
char stack[8192] __attribute__((aligned(4096)));
int x = 0;

void fn(void *arg) {
  x++;
  int fd = open("console", O_RDWR);
  char b[] = "[fn] updated x\n";
  write(fd, b, strlen(b));
  while(1);
}

int main(void) {
  ..
  int pid = clone(fn, NULL, stack);
  while (x == 0)
    sleep(1);
  printf(fd, "[main] clone working, x=%d\n", x);
  while(1);
}
```

> Note that you need not handle `arg` in the implementation of `clone` yet.

## Part 3: Pass arguments to the child thread's function

Recall that the `exec` system call initializes the stack with arguments and a
dummy return address `0xffffffff`. We need to do something similar in `clone`.
Push the argument `arg` and a dummy return address (`0xffffffff`) onto the child
thread's stack. 

In `test/p3/init.c`, we pass two arguments to `fn`. The file descriptor to
console and a local variable `y`. The function `fn` updates the global variable
`x` to `y+1`. The main thread checks whether the updated value of `x` is equal
to `y+1`. 

```c
// page aligned stack
char stack[8192] __attribute__((aligned(4096)));
int x = 0;

void fn(void *arg) {
  int *args = (int*)arg;
  int fd = args[0];
  x = args[1] + 1;
  char b[] = "[fn] updated x\n";
  write(fd, b, strlen(b));
  exit();
}

int main(void) {
  ..
  int y = 10;
  int args[2];
  args[0] = fd;
  args[1] = y;

  int pid = clone(fn, (void*)args, stack);
  while (x != y + 1)
    sleep(1);
  printf(fd, "[main] clone working, x=%d\n", x);
  while(1);
}
```

## Part 4: `join` system call to wait for the new thread to exit

Now we want to let the main thread wait for the child thread to finish.

Consider `test/p4/init.c`. The child thread increments a global variable `x`
until it is equal to 2. The main thread calls `join` to **wait** for the child
thread and checks if `x` is equal to 2.

```c
// page aligned stack
char stack[8192] __attribute__((aligned(4096)));
int x = 0;

void fn(void *arg) {
  int fd = *(int*)arg;
  while (x < 2) {
    x++;
    printf(fd, "[fn] updated x to %d\n", x);
    sleep(10);
  }
  exit(); // this exit will unblock the join in the main thread
}

int main(void) {
  int fd = open("console", O_RDWR);
  int pid = clone(fn, &fd, stack);
  
  int join_pid = join(pid);
  if (x != 2) {
    printf(fd, "[main] failed: x != 2\n");
    exit();
  }
  printf(fd, "[main] join working\n");
  while(1);
}
```

In `proc.c`, you will find `int join(int pid)`. It currently has the exact same
functionality as `wait`. We want to make two changes:

1. Modify the function to wait for the specific thread (identified by `pid`) to
`exit`. Carefully think about how you can distinguish *child threads* from *child
processes*. Calling `join` with the `pid` of a *child process* should just return
-1.

2. Modify the function to not free the address space of the child thread, since
the child thread runs in the same address space as the main thread.

## Part 5: User-level threading library to manage thread stacks

So far, we were hard coding a `stack` to create just a single thread. Let us now
implement the following functions in `thread.c` to support creating multiple
threads:

1. `thread_create` mallocs a stack of size `2*PGSIZE` and passes it to `clone`.

   > Hint: xv6 can only create a maximum of `NPROC` processes (and hence `NPROC`
   > threads). You can track the allocated stacks accordingly.

2. `thread_join` invokes the `join` system call and frees the stack that was
allocated in `thread_create`.

`test/p5/init.c` is same as p4 but instead of `clone` and `join`, we call the
above wrapper functions. Notice that we no longer pass a `stack` as it is
internally managed by the `thread_create` and `thread_join` methods.

```c
int main(void) {
  int fd = open("console", O_RDWR);
  int pid = thread_create(fn, &fd);
  int join_pid = thread_join(pid);
  if (x < 2) {
    printf(fd, "[main] failed: x < 2\n");
    exit();
  }
}
```

## Part 6: Prevent stack overflows in child threads

In this part, we prevent stack overflows in the child thread.

`test/p6/init.c` creates a child thread that overflows its stack. The child
thread calls a recursive function. This function allocates a data block of size
4000 on the stack. The test expects that `recursive_fn` will be able to allocate
the `data` block once. In the next recursion, it shall fail as the stack will
only be of one `PGSIZE` = 4096 bytes. The child thread shall get killed by the
OS trap handler, when it overflows the stack.

```c
void recursive_fn(int fd, int depth) {
    volatile char data[4000]; // data block
    if (depth < 2) recursive_fn(fd, depth + 1);
    else while(1);
}

void fn(void *arg) {
    int fd = *(int*)arg;
    recursive_fn(fd, 1);
    exit();
}

int main(void) {
    ..
    int pid = thread_create(fn, &fd);
    thread_join(pid); 
    ..
}
```

> ### Hint: 
>
> xv6 prevents stack overflow by inserting a **guard page** just below the
> stack.  This is an inaccessible page (without the user bit) that triggers a
> page fault when accessed.
> 
> Modify `thread_create` and `clone` to have a similar functionality. 
> `clone` may assume that it will be passed two pages in `stack` with a
> page-aligned address. Then within clone, make the lower page inaccessible. 
> 
> From `thread_create`, we must pass a page-aligned block of `2*PGSIZE`:
> one page for the stack and one for the guard page. 
> 
> For simplicity, you may allocate a bigger block in `thread_create` and then
> give a page-aligned address to `clone`.

## Submission

Run `bash test.sh none`. This produces a `errata-lab-exam.tar.gz` file inside the
`submit` directory. Please submit this directly on moodle.
