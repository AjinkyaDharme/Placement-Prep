#include "types.h"
#include "user.h"

// Allocates a user stack and spawns a new thread.
// fn: the pointer to the function to be executed in the new thread.
// arg: the argument to fn.
// Returns the thread ID on success, or -1 on error.
uint ptr_stacks[64];
void* raw_stacks[64];

int
thread_create(void (*fn)(void*), void* arg)
{
  uint raw, aligned;
  void *raw_stack;
  int tid;

  // Allocate enough bytes to carve out a page-aligned 2-page block.
  if((raw_stack = malloc(3*4096)) == 0)
    return -1;

  raw = (uint)raw_stack;
  aligned = (raw + 4095) & ~4095;

  tid = clone(fn, arg, (void*)aligned);
  if(tid < 0){
    free(raw_stack);
    return -1;
  }

  ptr_stacks[tid] = aligned;
  raw_stacks[tid] = raw_stack;
  return tid;
}

// Waits for a thread to exit and frees its user stack.
// pid: the thread ID to wait for.
// Returns the joined thread's ID on success, or -1 on error.
int
thread_join(int pid)
{
  if(join(pid) == -1){
    return -1;
  }

  free(raw_stacks[pid]);
  raw_stacks[pid] = 0;
  ptr_stacks[pid] = 0;
  return pid;
}
