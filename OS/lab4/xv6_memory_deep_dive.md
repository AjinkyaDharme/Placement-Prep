# xv6 Memory Deep Dive — COL331 Lab 4

---

## Part 1: Boot → Shell — Physical to Virtual

### Phase 0: What does "virtual address" even mean at compile/link time?

When the compiler compiles any C file, every pointer, every function call, every global variable
reference — the compiler emits addresses. But *which* addresses? The **linker decides** where
things will live.

Look at `kernel.ld:12-14`:

```
. = 0x80100000;       ← tells linker: start placing code at THIS virtual address
.text : AT(0x100000)  ← but AT() says: actually PUT the bytes at physical 0x100000
```

This is the key split. The linker gives every kernel symbol a **virtual address** starting at
`0x80100000` (= `KERNBASE + EXTMEM`). So when C code says `&some_global`, the compiler emits
`0x801xxxxx`. But the **actual bytes on disk** are physically laid out starting at `0x100000`.

So the kernel binary has two worlds baked into it at link time:
- **VMA (Virtual Memory Address)**: `0x80100000` — what the code *thinks* addresses are
- **LMA (Load Memory Address)**: `0x100000` — where the bootloader *actually writes* the bytes

---

### Phase 1: BIOS → Bootloader (purely physical, no paging)

The CPU powers on in **real mode** (16-bit). The BIOS runs from ROM. It loads the **boot block**
(512 bytes from sector 0 of disk) into physical address `0x7C00` and jumps there.

`bootasm.S`: switches to **protected mode** (32-bit), still no paging. CR0.PG = 0. Every address
is a physical address.

Then it calls `bootmain()`. Key lines from `bootmain.c`:

```c
elf = (struct elfhdr*)0x10000;   // raw physical address — paging is OFF
readseg((uchar*)elf, 4096, 0);   // read kernel ELF header from disk

// loads each segment to ph->paddr  ← this is the LMA (physical 0x100000)
pa = (uchar*)ph->paddr;
readseg(pa, ph->filesz, ph->off);

entry = (void(*)(void))(elf->entry);  // entry = V2P_WO(entry) = physical address of entry
entry();   // jumps to physical address of entry
```

**Crucial**: `bootmain` uses raw physical addresses because paging is off. It reads the kernel
from disk to physical `0x100000`. Then it jumps to `elf->entry` which is `_start` — defined in
`entry.S` as `_start = V2P_WO(entry)`, i.e. the **physical** address of `entry`. Because again
— paging is still off, so we can't use the virtual `0x80100000` yet.

---

### Phase 2: entry.S — The Critical Transition (turning paging ON)

Now we're at physical address `~0x100000`, executing `entry.S`. Paging is still off.

```asm
movl $(V2P_WO(entrypgdir)), %eax   ← physical address of entrypgdir
movl %eax, %cr3                    ← load page directory
orl  $(CR0_PG|CR0_WP), %eax
movl %eax, %cr0                    ← PAGING IS NOW ON
```

But wait — the very next instruction after enabling paging is still at a physical address around
`0x100000`. How does that not crash?

`entrypgdir` (in `main.c`):

```c
pde_t entrypgdir[NPDENTRIES] = {
  [0]                  = (0) | PTE_P | PTE_W | PTE_PS,  // VA [0, 4MB) → PA [0, 4MB)
  [KERNBASE>>PDXSHIFT] = (0) | PTE_P | PTE_W | PTE_PS,  // VA [KERNBASE, KERNBASE+4MB) → PA [0, 4MB)
};
```

This is a **temporary** 2-entry page directory with 4MB "superpage" entries (`PTE_PS`). It maps:
1. VA `[0, 4MB)` → PA `[0, 4MB)` — **identity map** so the next few instructions don't crash
2. VA `[0x80000000, 0x80400000)` → PA `[0, 4MB)` — the "high" kernel mapping

Right after enabling paging, the CPU is still executing at `~0x100000` (low VA), which works
because of mapping #1. Then:

```asm
movl $(stack + KSTACKSIZE), %esp   ← stack symbol has HIGH virtual address (0x801xxxxx)
mov $main, %eax                    ← main has HIGH virtual address
jmp *%eax                          ← jump to 0x801xxxxx — now in "high" kernel space
```

After `jmp *%eax`, the CPU is now executing at a high virtual address. The identity map
(entry #0) is no longer needed — it'll be thrown away when `kvmalloc()` installs the real
page table.

---

### Phase 3: main() — Setting up the real kernel page table

`main()` runs at virtual address `0x801xxxxx`. Now:

```c
kinit1(end, P2V(4*1024*1024));  // set up physical page allocator for [end, 4MB)
kvmalloc();                      // build the REAL kernel page table (kpgdir) and switch to it
```

`kvmalloc()` calls `setupkvm()`, which uses the `kmap[]` table in `vm.c`:

```c
{ (void*)KERNBASE,  0,            EXTMEM,    PTE_W },  // VA 0x80000000..0x80100000 → PA 0..0x100000
{ (void*)KERNLINK,  V2P(KERNLINK), V2P(data), 0     },  // kernel text (r/o)
{ (void*)data,      V2P(data),    PHYSTOP,   PTE_W },  // kernel data + free memory
{ (void*)DEVSPACE,  DEVSPACE,     0,         PTE_W },  // MMIO devices
```

After `kvmalloc()` switches CR3 to `kpgdir`, `entrypgdir` is abandoned.

---

### Phase 4: User Processes

Every process gets its own page table built by `setupkvm()` + `allocuvm()`. The layout:

```
Virtual address space of a user process:

0x00000000 ┌──────────────────────────────┐
           │  user text + data + stack    │  ← VA 0 to KERNBASE
0x80000000 ├──────────────────────────────┤
           │  kernel mappings             │  ← same in every process's page table
           │  (PTE_U not set → user       │     user-mode accesses to this range fault
           │   cannot access this)        │
0xFFFFFFFF └──────────────────────────────┘
```

**Every process's page table has the full kernel mapped in the upper half.** This is how
syscalls work — when a syscall or interrupt fires, the CPU switches to kernel mode but **keeps
the same CR3**. It can now access `0x80xxxxxx` addresses because CPL=0 bypasses the `PTE_U`
restriction.

---

### When does CR3 switch?

- **Process A → kernel (syscall/interrupt)**: CR3 stays as process A's page table.
- **Kernel → process B (scheduler)**: `switchuvm(B)` loads B's `pgdir` into CR3.
- **No runnable process**: scheduler uses `kpgdir` directly — only kernel mappings.

---

### The Core Mental Model: Always Virtual Addresses

**Yes, you always use virtual addresses — even in kernel mode.**

The CPU always translates through the page table as long as `CR0.PG=1`. In kernel mode, every
pointer like `char *p = kalloc()` returns a **virtual address** in `[0x80000000, 0x80400000)`.

The magic is that the kernel mapping is a **fixed offset**: `VA = PA + 0x80000000`.

```c
// memlayout.h
#define V2P(a) (((uint) (a)) - KERNBASE)
#define P2V(a) ((void *)(((char *) (a)) + KERNBASE))
```

The one place physical addresses appear *explicitly* in kernel C code is when manipulating page
tables — PTEs store physical addresses, so you must `P2V` them before dereferencing.

---

---

## Part 2: Detailed Questions

---

### Q1: How does PTE_PS cause 4MB pages? What bit does it set?

`PTE_PS` = `0x080` — bit 7 of a page directory entry.

The x86 paging hardware has two modes for interpreting a PDE:

**Normal mode (PTE_PS = 0):**
```
PDE bits [31:12] = physical address of a page table
The hardware then fetches pgtab[PTX(va)] to get the final physical page.
Total: 10-bit PDX + 10-bit PTX + 12-bit offset = 4KB page.
```

**PSE mode (PTE_PS = 1):**
```
PDE bits [31:22] = physical address of a 4MB frame (upper 10 bits only)
Bits [21:12] of the PDE are ignored (or used for PAT in newer CPUs).
The hardware skips the page table lookup entirely.
Total: 10-bit PDX + 22-bit offset = 4MB page.
```

But PSE mode must first be enabled globally — that's what this line in `entry.S` does:

```asm
movl %cr4, %eax
orl  $(CR4_PSE), %eax   ← sets bit 4 of CR4: "Page Size Extension" enable
movl %eax, %cr4
```

So: `CR4.PSE=1` unlocks the feature globally, then `PTE_PS=1` in any individual PDE activates a
4MB superpage for that directory entry.

`entrypgdir` uses two such entries:

```c
[0]                  = (0) | PTE_P | PTE_W | PTE_PS   // PA frame = 0, size = 4MB
[KERNBASE>>PDXSHIFT] = (0) | PTE_P | PTE_W | PTE_PS   // PA frame = 0, size = 4MB
```

Both map to `PA=0`, which covers `[0, 4MB)` of physical memory — enough to hold the kernel
that was loaded at `0x100000`.

Once `kvmalloc()` sets up the real page table with 4KB pages, superpages are no longer used.

---

### Q2: How does the `end` symbol actually point at the end of the kernel?

`end` is a **linker-defined symbol**, not a C variable. It has no storage — it's just a label
the linker places at a specific address. Look at `kernel.ld`:

```
.bss : {
    *(.bss)
}

PROVIDE(end = .);    ← "." = current address = just past the last BSS byte
```

The linker lays out sections in order: `.text`, `.rodata`, `.stab`, `.stabstr`, `.data`, `.bss`.
After placing all of them, `"."` (the location counter) sits at the first byte *after* the BSS
section. The `PROVIDE(end = .)` directive creates a symbol called `end` at exactly that address.

In C code you see:

```c
extern char end[];   // declaration — no array, just a label
```

`end[]` is declared as a zero-length array (it's a C trick to get a pointer to the symbol's
address without implying storage). When you write `end` in C, you get the virtual address of
the byte immediately after the kernel's BSS section.

Since all kernel symbols have VMA starting at `0x80100000`, `end` will be something like
`0x80107000` depending on kernel size. And `V2P(end)` gives the physical address just past the
kernel image.

This is used directly in `main()`:

```c
kinit1(end, P2V(4*1024*1024));
```

"Start the physical page allocator from the first free physical byte after the kernel image, up
to 4MB." Physical pages below `V2P(end)` are occupied by kernel code/data and must not be
handed out.

---

### Q3: PHYSTOP is 4MB — how do we map MMIO at `0xFE000000`?

This is a common point of confusion. The answer: **MMIO is not RAM, it doesn't need physical
page frames.**

`PHYSTOP = 0x400000` (4MB) is only the limit of **usable RAM** that xv6 manages. The physical
address space of an x86 machine is 4GB (`0x00000000..0xFFFFFFFF`). Most of it above `PHYSTOP`
is either unmapped or occupied by device registers.

MMIO works by the chipset **responding to certain physical address ranges** on the memory bus
instead of RAM chips responding. When the CPU performs a load/store to `0xFE000000`, the bus
routes it to the I/O APIC's registers, not to any DRAM.

So to access MMIO in xv6, you just need a **page table mapping** that points a virtual address
to the device's physical address. No RAM frame is allocated — the PTE just says "VA
`0xFE000000` → PA `0xFE000000`" and the hardware does the rest.

That's exactly what this `kmap` entry does:

```c
{ (void*)DEVSPACE, DEVSPACE, 0, PTE_W }
```

- Virtual: `0xFE000000`
- Physical start: `0xFE000000`
- Physical end: `0` — but look at `setupkvm()`:

```c
mappages(pgdir, k->virt, k->phys_end - k->phys_start, ...)
```

`0 - 0xFE000000` underflows to `0x02000000` (32MB) in unsigned arithmetic. This maps 32MB of
device address space — a known convention for the DEVSPACE region. The `panic("PHYSTOP too
high")` check in `setupkvm()` ensures that RAM doesn't reach `DEVSPACE`, keeping the two ranges
separate.

---

### Q4: Why cast `.virt` to `void*` in the kmap struct?

```c
static struct kmap {
  void *virt;       ← why void*?
  uint phys_start;
  uint phys_end;
  int perm;
} kmap[] = {
  { (void*)KERNBASE, 0, EXTMEM, PTE_W },
  ...
};
```

`KERNBASE` is defined as `0x80000000` — a plain integer literal. Without a cast, initializing
`void *virt = 0x80000000` would be an implicit integer-to-pointer conversion, which is
technically undefined behavior in C and generates a warning.

The cast `(void*)KERNBASE` explicitly says "treat this integer as a memory address". `void*` is
the right type here because:
1. It's a generic pointer — no implied element type or dereference semantics.
2. `mappages` takes a `void *va` as its first argument, so the type flows naturally.
3. It signals intent: this is an address, not a number to do arithmetic with.

---

### Q5: Why does `P2V` cast to `char*` first, while `V2P` casts to `uint`?

```c
#define V2P(a) (((uint) (a)) - KERNBASE)
#define P2V(a) ((void *)(((char *) (a)) + KERNBASE))
```

**`V2P` uses `uint`:**

You're going from pointer → integer. You just want the raw bit pattern of the address as an
unsigned 32-bit number. `(uint)(a)` is the standard C idiom for "give me the numeric value of
this pointer." Arithmetic on `uint` is well-defined.

**`P2V` uses `char*` first:**

You're going from integer → pointer. The problem is you can't do `integer + KERNBASE` in
pointer arithmetic — you can only add integers to *pointers*, and the result type depends on
the pointer's element type. If you cast to `int*` first, then `+KERNBASE` would mean
`+KERNBASE * sizeof(int)` = `+KERNBASE * 4`. That's wrong.

`char*` is the trick: `sizeof(char) == 1`, so `(char*)(a) + KERNBASE` advances by exactly
`KERNBASE` bytes, which is what you want. Then the outer `(void*)` cast strips the type,
giving a generic pointer.

In short:
- **`V2P`**: pointer → `uint` → subtract. Simple.
- **`P2V`**: `uint` → `char*` (so arithmetic is byte-level) → add → `void*`.

---

---

## Part 3: Memory Allocators in xv6

There are essentially two levels of allocators:

1. **Physical page allocator** (`kalloc.c`): manages raw 4KB physical pages
2. **User virtual memory allocator** (`vm.c`): manages a process's virtual address space

---

### 3.1 Physical Page Allocator: `kalloc` / `kfree`

**Data structure:** a singly-linked free list of pages.

```c
struct run {
  struct run *next;   // next free page
};

struct {
  struct spinlock lock;
  int use_lock;
  uint num_free_pages;
  struct run *freelist;  // head of free list
} kmem;
```

The key insight: **each free page stores its own `struct run` at the beginning of itself.**
There's no separate metadata array. When a page is free, its first 4 bytes are a pointer to
the next free page.

**`kfree(char *v)`** — return a page to the allocator:

```c
void kfree(char *v) {
  // v must be: page-aligned, within kernel (>= end), physical addr < PHYSTOP
  if((uint)v % PGSIZE || v < end || V2P(v) >= PHYSTOP)
    panic("kfree");

  memset(v, 1, PGSIZE);   // fill with 0x01 — catch use-after-free bugs

  r = (struct run*)v;      // reuse the page's own memory for the list node
  r->next = kmem.freelist;
  kmem.freelist = r;       // prepend to free list
}
```

Notice `v` is a **kernel virtual address** (`0x80xxxxxx`). The assertion `V2P(v) >= PHYSTOP`
converts to physical to check bounds.

**`kalloc()`** — allocate one physical page:

```c
char* kalloc(void) {
  r = kmem.freelist;
  if(r) {
    kmem.freelist = r->next;
    kmem.num_free_pages--;
  }
  if (!r) {
    swap_out_victim_page();   // ← your lab 4 code! evict a page to disk
    return kalloc();          // retry recursively
  }
  return (char*)r;            // returns a kernel virtual address
}
```

`kalloc()` always returns a **kernel virtual address**, or 0 on failure.

---

### 3.2 Two-Phase Initialization: `kinit1` and `kinit2`

Why two phases? Because during early boot, only 4MB of physical memory is mapped (via
`entrypgdir`). You can't call `kfree` on pages that aren't mapped yet.

```c
// In main():
kinit1(end, P2V(4*1024*1024));  // Phase 1: free pages from [end, 4MB) — only mapped range
kvmalloc();                      // install full page table — now all of PHYSTOP is mapped
...
kinit2(P2V(4*1024*1024), P2V(PHYSTOP));  // Phase 2: free remaining pages [4MB, PHYSTOP)
```

`kinit1` also sets `use_lock = 0` — no spinlock needed yet because only one CPU is running.
`kinit2` sets `use_lock = 1` — other CPUs are now running, locking is required.

**`freerange(vstart, vend)`** — internal helper, just calls `kfree` on each page:

```c
void freerange(void *vstart, void *vend) {
  char *p = (char*)PGROUNDUP((uint)vstart);  // round up to page boundary
  for(; p + PGSIZE <= (char*)vend; p += PGSIZE)
    kfree(p);
}
```

All arguments are **kernel virtual addresses** (they come from `P2V(...)` calls).

---

### 3.3 User VM Allocator: `allocuvm` / `deallocuvm`

These manage a process's virtual address space growth and shrinkage. They work at a higher level
— allocating physical pages and installing PTEs.

**`allocuvm(pgdir, oldsz, newsz)`** — grow a process from `oldsz` to `newsz`:

```c
int allocuvm(pde_t *pgdir, uint oldsz, uint newsz) {
  // newsz must be below KERNBASE — user can never map kernel space
  if(newsz >= KERNBASE) return 0;

  for(a = PGROUNDUP(oldsz); a < newsz; a += PGSIZE) {
    mem = kalloc();                          // get a physical page (returns kernel VA)
    myproc()->rss += PGSIZE;
    memset(mem, 0, PGSIZE);                  // zero it
    mappages(pgdir, (char*)a, PGSIZE, V2P(mem), PTE_W|PTE_U);
    //              ↑ user VA          ↑ physical addr stored in PTE
  }
}
```

`a` is a user virtual address (`0..KERNBASE`). `mem` is a kernel virtual address. `V2P(mem)`
converts it to the physical address that gets stored in the PTE.

**`deallocuvm(pgdir, oldsz, newsz, p)`** — shrink a process:

```c
for(a = PGROUNDUP(newsz); a < oldsz; a += PGSIZE) {
  pte = walkpgdir(pgdir, (char*)a, 0);
  if(*pte & PTE_P) {
    pa = PTE_ADDR(*pte);       // physical address from PTE
    char *v = P2V(pa);         // convert to kernel VA so we can kfree it
    kfree(v);
    *pte = 0;
  } else if (*pte & PTE_SO) {  // swapped-out page (your lab 4!)
    mark_swap_slot_free(*pte >> PTXSHIFT);
    *pte = 0;
  }
}
```

**`copyuvm(pgdir, sz, p)`** — used by `fork()` to copy parent's address space:

```c
for(i = 0; i < sz; i += PGSIZE) {
  pte = walkpgdir(pgdir, (void*)i, 0);
  pa = PTE_ADDR(*pte);                    // physical addr from parent's PTE
  mem = kalloc();                          // new physical page for child
  memmove(mem, (char*)P2V(pa), PGSIZE);   // copy content: P2V(pa) = kernel VA of parent's page
  mappages(d, (void*)i, PGSIZE, V2P(mem), flags);
}
```

---

### 3.4 `umalloc` — User-Space `malloc`

`umalloc.c` implements `malloc`/`free` for user programs. It calls `sbrk()` (which calls
`growproc()` → `allocuvm()`) to expand the heap when it needs more memory. This operates
entirely in user virtual addresses (`0..KERNBASE`). The kernel never sees `umalloc` — it only
sees the `sbrk` syscall.

---

---

## Part 4: When to Convert Addresses — The Complete Guide

The fundamental rule:

> **The CPU always works with virtual addresses (while paging is on).**
> **PTEs always store physical addresses (hardware requirement).**
> **Everything else follows from these two facts.**

---

### Rule 1: Values you store IN a PTE must be physical

The x86 MMU reads PTEs and interprets bits `[31:12]` as a physical page frame number.
If you put a virtual address there, the hardware will try to access the *wrong* physical memory.

```c
// CORRECT: store physical address in PTE
*pte = V2P(mem) | PTE_P | PTE_W | PTE_U;

// WRONG: storing virtual address in PTE — hardware will go to wrong memory
*pte = (uint)mem | PTE_P | PTE_W | PTE_U;   // BUG
```

---

### Rule 2: Values you read FROM a PTE are physical — convert before dereferencing

`PTE_ADDR(*pte)` gives you a physical address. You cannot dereference it directly.

```c
// CORRECT
pte_t *pgtab = (pte_t*) P2V(PTE_ADDR(*pde));   // convert to kernel VA first

// WRONG: dereferencing a physical address as if it were virtual
pte_t *pgtab = (pte_t*) PTE_ADDR(*pde);         // BUG — physical 0x100000 ≠ virtual 0x100000
```

---

### Rule 3: `kalloc()` returns a kernel virtual address — use it directly in kernel code

```c
char *mem = kalloc();         // 0x80xxxxxx — kernel virtual address
memset(mem, 0, PGSIZE);       // CORRECT: CPU accesses via virtual address
memmove(mem, src, PGSIZE);    // CORRECT

// When you need to put it in a PTE:
*pte = V2P(mem) | flags;      // CORRECT: convert to physical for PTE storage

// When you need to free it:
kfree(mem);                   // CORRECT: kfree takes a kernel VA
kfree((char*)V2P(mem));       // WRONG: kfree checks v >= end (a kernel VA), would panic
```

---

### Rule 4: `V2P` is only valid for kernel addresses (`>= KERNBASE`)

`V2P(a) = a - KERNBASE`. This only makes sense if `a` is a kernel virtual address.

```c
// CORRECT
uint pa = V2P(some_kernel_ptr);   // kernel VA → physical

// WRONG: applying V2P to a user virtual address
uint pa = V2P(user_va);           // user VA - KERNBASE = garbage physical address
```

To get the physical address of a user virtual address, you must walk the page table:

```c
pte_t *pte = walkpgdir(p->pgdir, (void*)user_va, 0);
uint pa = PTE_ADDR(*pte);   // the correct physical address
```

---

### Rule 5: `lcr3()` takes a physical address

CR3 is a hardware register — it stores the physical address of the page directory. You always
see:

```c
lcr3(V2P(kpgdir));      // switchkvm()
lcr3(V2P(p->pgdir));    // switchuvm()
```

`kpgdir` and `p->pgdir` are returned by `kalloc()` — kernel virtual addresses. `V2P` converts
them for the hardware.

---

### Rule 6: User virtual addresses passed via syscall need page table walking

When a user process calls `write(fd, buf, n)`, `buf` is a user virtual address. In kernel code,
you cannot dereference it directly because the kernel's own virtual address space is the upper
half. You must either:

1. Walk the user's page table to find the physical address, then `P2V` it (see `uva2ka()` in
   `vm.c`).
2. Or copy through `copyout`/`copyin` which handle this for you.

---

### Rule 7: Which casts are safe vs dangerous

| Cast | Safe? | When |
|------|-------|------|
| `(char*)kalloc_result` | Safe | `kalloc` always returns `char*` (kernel VA) |
| `(uint)kernel_ptr` | Safe | Converts kernel VA to integer for arithmetic |
| `(void*)integer_address` | Safe with care | Integer must be a valid VA for the context |
| `P2V(physical_addr)` | Safe | Only when `physical_addr < PHYSTOP` |
| `V2P(kernel_va)` | Safe | Only when `kernel_va >= KERNBASE` |
| `V2P(user_va)` | **Dangerous** | Gives wrong physical address silently |
| `(pte_t*)PTE_ADDR(*pde)` | **Dangerous** | `PTE_ADDR` gives PA — you must `P2V` first |
| `(pte_t*)P2V(PTE_ADDR(*pde))` | Safe | Correct pattern everywhere in `vm.c` |
| `(char*)physical_addr` | **Dangerous** | Dereferencing will access wrong memory |

---

### The Decision Tree

```
I have a value X and I want to use it as a pointer to read/write memory:
  ├─ Is X >= KERNBASE? → it's a kernel VA → use directly as pointer
  ├─ Is X < PHYSTOP and looks like a physical address?
  │    → P2V(X) first, then use as pointer
  ├─ Is X a user VA (0..KERNBASE)?
  │    → walk the page table to find PA, then P2V(PA) to access content
  └─ Is X extracted from a PTE via PTE_ADDR()?
       → always physical → P2V(X) before dereferencing

I have a kernel VA and want to store it somewhere:
  ├─ Into a PTE? → V2P(va) → store the physical address
  ├─ Into CR3? → V2P(va) → store the physical address
  ├─ Into a normal pointer/struct field? → store directly (it's already a VA)
  └─ Pass to kfree? → pass directly (kfree takes a kernel VA)
```

---

### Your swap code — correctness check

**`swap_out_page`:**
```c
uint pa = PTE_ADDR(*page);    // ← physical address from PTE ✓
char *va = P2V(pa);           // ← convert to kernel VA to read the page ✓
move_page_memory_to_disk(ROOTDEV, va, blockno);  // ← uses VA ✓
kfree(va);                    // ← kfree takes kernel VA ✓
*page = (blockno << PTXSHIFT) | flags;  // ← storing block number, not a PA, special case ✓
```

**`swap_in_page`:**
```c
char *new_va = kalloc();       // ← kernel VA ✓
move_page_disk_to_memory(ROOTDEV, new_va, blockno);  // ← uses VA ✓
*pte = (V2P(new_va) | flags); // ← V2P: converting kernel VA to PA before storing in PTE ✓
mark_swap_slot_free(blockno);  // ← blockno is not a PA, it's a disk block number ✓
```

**`get_victim_page`:**
```c
pte_t* pte = (pte_t*) P2V(PTE_ADDR(pde[i]));  // ← PTE_ADDR gives PA, P2V converts ✓
```

All address conversions in your swap implementation are correct.

---

---

## Part 5: Follow-up Questions

---

### Q1: `V2P(a)` — does `a` need to be `char*`? What about `void*`?

Short answer: **no, `void*` would also work.** Your instinct is right.

```c
#define V2P(a) (((uint) (a)) - KERNBASE)
```

The only thing this macro does to `a` is cast it to `uint`. In C, you can cast *any* pointer
type to `uint` (on a 32-bit system where both are 4 bytes). `char*`, `void*`, `pde_t*`, `int*`
— all work. The macro doesn't care about the element type because after the `(uint)` cast,
you're just doing integer subtraction.

So there's no semantic requirement that `a` be `char*`. The reason `V2P` appears to "expect"
`char*` is simply because the most common callers pass `char*` values (from `kalloc()`), and
the macro was written without needing to be more specific. You could write:

```c
pde_t *kpgdir = ...;
lcr3(V2P(kpgdir));      // kpgdir is pde_t* — works fine
```

And it does, all over the codebase.

`P2V` is the one that actually *cares* about the type — because `P2V` does pointer arithmetic,
and the type determines the stride. That's why it forces `(char*)` internally (see the previous
section on P2V).

---

### Q2: How is `(char*)r` a smooth cast if `r` is `struct run*`?

```c
struct run {
  struct run *next;
};
// ...
r = kmem.freelist;
// ...
return (char*)r;
```

In C, **any pointer can be cast to any other pointer type**. The cast only changes the
*compiler's interpretation* of the bits — it does not change the actual address value at all.
`(char*)r` and `r` hold the exact same address. The difference is just what you can do with it:

- `r` typed as `struct run*`: compiler lets you do `r->next`
- `(char*)r` typed as `char*`: compiler lets you do `r[0]`, `r+1` (byte arithmetic), pass to
  functions that expect `char*` like `kfree`, `memset`

The cast is smooth because **the underlying thing — a 4KB page — doesn't have a fixed type.**
It's just bytes. Right now those first 4 bytes hold a `struct run *next` pointer. After
`kalloc()` returns it, the caller will overwrite those bytes with whatever they want (a process
struct, a page table, pipe data, etc.). The `(char*)` cast is just saying "I want to hand over
this address as a generic byte pointer."

This is idiomatic C: `char*` is the universal "raw memory" pointer. `void*` would also work but
`char*` has the advantage of allowing byte arithmetic, which `void*` does not in standard C.

---

### Q3: C Pointer Cast Cheatsheet

The confusion comes from mixing up three different things:
1. **Why** you're casting (what you want to achieve)
2. **What** the cast actually does (changes compiler type, not bits)
3. **When** arithmetic changes with type

#### The Golden Rule

> A pointer cast **never changes the address value**. It only changes what the compiler allows
> you to do with it, and how pointer arithmetic scales.

#### Cast Table

| Cast | What it does | When to use | Danger |
|------|-------------|-------------|--------|
| `(uint)ptr` | Pointer → integer, raw address value | When you need arithmetic on addresses (`V2P`), or storing in a PTE | None if pointer ≤ 32 bits |
| `(char*)int_val` | Integer → pointer, byte-granular | When you have a raw address and need to dereference it byte-by-byte, or pass to `kfree`/`memset` | The integer must be a valid VA |
| `(void*)int_val` | Integer → generic pointer | When passing an address to a function taking `void*`, no arithmetic needed | Can't do arithmetic on `void*` in standard C |
| `(void*)char_ptr` | Typed pointer → generic | Passing to functions like `mappages(pgdir, va, ...)` that take `void*` | None |
| `(SomeStruct*)char_ptr` | Raw bytes → structured | Interpreting a raw page as a specific struct | Must ensure alignment |
| `(char*)struct_ptr` | Structured → raw bytes | Treating struct as raw bytes, byte arithmetic | Fine for reading; aliasing rules apply for writing |
| `(pte_t*)P2V(addr)` | Physical address → pointer to page table | Reading a page table from a PDE | Must P2V first, never cast raw physical to pointer |

#### Pointer Arithmetic Scaling

This is the critical piece:

```c
int   *p = (int*)   0x80100000;  p + 1  →  0x80100004  (advances 4 bytes)
short *p = (short*) 0x80100000;  p + 1  →  0x80100002  (advances 2 bytes)
char  *p = (char*)  0x80100000;  p + 1  →  0x80100001  (advances 1 byte)
void  *p = (void*)  0x80100000;  p + 1  →  ILLEGAL in standard C
uint   n = (uint)   0x80100000;  n + 1  →  0x80100001  (plain integer addition)
```

This is exactly why `P2V` uses `(char*)`:

```c
#define P2V(a) ((void *)(((char *) (a)) + KERNBASE))
//                        ↑ char* so +KERNBASE means +KERNBASE bytes, not +KERNBASE*4
```

If it were `(int*)`, `+KERNBASE` would overshoot by 4x.

#### The `uint` ↔ pointer duality

On 32-bit x86, pointers and `uint` are both 4 bytes. They're bit-for-bit identical. The
compiler just refuses to mix them without an explicit cast. So:

```c
uint addr = 0x80100000;
char *p   = (char*)addr;   // same bits, now typed as pointer
uint back = (uint)p;       // same bits again, back to integer
```

No bits changed at any step. The casts are purely telling the compiler "trust me, this is an
address / this is a number."

---

### Q4: Is process size assumed to be `end_of_process - 0`? But isn't VA 0 unmapped?

Yes, xv6 **does** assume `size = highest_mapped_VA - 0`. This is tracked in `proc->sz`.

And yes, **VA 0 is mapped in user processes** — your earlier intuition that "0 is unmapped"
only applies to the kernel page table (`kpgdir`). User processes are different.

Look at `inituvm()` which sets up the very first process:

```c
mappages(pgdir, 0, PGSIZE, V2P(mem), PTE_W|PTE_U);  // maps VA 0 explicitly
```

The init process's code is loaded at virtual address 0. And when `exec()` loads any program,
the ELF text segment starts at its `vaddr` which is typically 0. So in every user process, VA 0
is the start of the program text. It's mapped and valid.

The "null pointer = fault" property in normal Linux/macOS programs comes from the OS explicitly
leaving VA 0 unmapped. xv6 doesn't do that for user processes — VA 0 is code. This means in
xv6, a null pointer dereference in user mode would silently read the first instruction of the
program, not fault. (A real OS would `mprotect` that page to catch bugs.)

So `allocuvm(pgdir, oldsz, newsz)` with `oldsz=0` starts mapping from `PGROUNDUP(0) = 0`.
The entire range `[0, newsz)` is the process's address space, contiguous from VA 0.

```
VA layout of a user process:
0x00000000  ┌──────────┐ ← code (text) starts here
            │  text    │
            │  data    │
            │  bss     │
            │  heap →  │ ← grows up via sbrk/allocuvm
            │          │
            │  stack ← │ ← one page at KERNBASE - guard
0x7FFFFFFF  └──────────┘
0x80000000  ════ KERNBASE ════ (kernel space, not accessible from user mode)
```

`proc->sz` tracks the top of the heap. `oldsz = proc->sz`, `newsz = proc->sz + n`.

---

### Q5: `(void*)i` in `copyuvm` vs `(char*)a` in `deallocuvm` — why different casts?

Both `i` and `a` are `uint` — loop variables representing user virtual addresses. Both are
being cast to a pointer to pass to `walkpgdir(pgdir, const void *va, int alloc)`.

The second argument of `walkpgdir` is `const void*`. In C, **any pointer type implicitly
converts to `void*`**, but an integer does not — you need an explicit cast.

Both `(void*)i` and `(char*)a` are equally valid ways to do this:
- `(void*)i` → integer to void pointer directly
- `(char*)a` → integer to char pointer, then implicitly promoted to `const void*` by the
  function call

The difference is pure **coding style inconsistency**, not semantics. Both produce the same
address passed to `walkpgdir`. `walkpgdir` immediately does `PDX(va)` which casts `va` to
`uint` internally anyway, so the pointer type is irrelevant.

You will see this kind of inconsistency throughout xv6 — it was written by many people and
there's no enforced style. The safe rule: when you have a `uint` virtual address and need to
pass it as a pointer, cast to either `(void*)` or `(char*)` — both are correct.

---

### Q6: What is the difference between `malloc`, `umalloc`, `allocuvm`, and `kalloc`?

These operate at **four completely different levels of abstraction**. Think of them as a stack:

```
User program calls malloc()
        ↓  (when heap is exhausted, calls sbrk syscall)
Kernel: growproc() calls allocuvm()
        ↓  (for each new page needed)
Kernel: allocuvm() calls kalloc()
        ↓  (pops from free list)
Physical page allocator returns a page
```

#### `kalloc()` — physical page allocator (kernel only)

- Lives in: `kalloc.c`
- Who calls it: kernel code only (never user programs directly)
- What it returns: one 4096-byte physical page, as a **kernel virtual address**
- Unit: always exactly one page (4096 bytes), no smaller
- Mechanism: free list of pages, O(1) allocation
- Analogy: the OS giving out raw RAM

```c
char *page = kalloc();   // returns 0x80xxxxxx, one 4KB page
```

#### `allocuvm(pgdir, oldsz, newsz)` — user virtual address space extension (kernel only)

- Lives in: `vm.c`
- Who calls it: kernel code when a process grows (via `exec`, `sbrk`, `fork`)
- What it does: calls `kalloc()` for each page needed, installs PTEs in the process's page table
- Unit: pages (rounds up), operates on virtual address ranges
- Does NOT return memory to the caller — it maps memory into a process's address space
- Analogy: the OS extending a process's virtual memory map

```c
// Inside a syscall handler:
proc->sz = allocuvm(proc->pgdir, proc->sz, proc->sz + n);
// Now the process's virtual addresses [old_sz, old_sz+n) are mapped to physical pages
```

#### `malloc(nbytes)` / `umalloc.c` — user-space heap allocator

- Lives in: `umalloc.c`
- Who calls it: user programs (via standard C interface)
- What it does: sub-allocates within the heap, calls `sbrk()` to grow heap when needed
- Unit: arbitrary bytes (not page-granular)
- Mechanism: K&R free list with coalescing
- Analogy: libc malloc — carves up a big pool into small pieces

```c
// User program:
int *arr = malloc(100 * sizeof(int));   // asks for 400 bytes, gets a pointer
```

When the heap is exhausted, `morecore()` calls `sbrk(n)` which is a syscall → kernel calls
`allocuvm()` → which calls `kalloc()`.

#### The key distinctions

| | `kalloc` | `allocuvm` | `malloc` |
|---|---|---|---|
| Runs in | kernel | kernel | user |
| Returns | kernel VA pointer | nothing (maps into pgdir) | user VA pointer |
| Granularity | 4KB pages only | 4KB pages only | arbitrary bytes |
| Caller | kernel internals | kernel (exec/sbrk/fork) | user programs |
| Knows about processes | no | yes (takes pgdir) | no (user-space only) |

`umalloc.c` IS `malloc` for xv6 user programs. There's no separate libc — `umalloc.c` is
compiled into every user program alongside `ulib.c`.

---

---

## Part 6: Why `exec` Copies Arguments onto the Stack

### The Core Reason: `exec` destroys the caller's address space

`exec` replaces the process's entire virtual address space. The new `pgdir` is built fresh —
new physical pages loaded from the ELF binary. The old `pgdir` is then freed:

```c
// exec.c (commit sequence)
oldpgdir    = curproc->pgdir;
curproc->pgdir = pgdir;          // install new address space
curproc->tf->eip = elf.entry;   // new entry point
curproc->tf->esp = sp;           // new stack pointer
switchuvm(curproc);
freevm(oldpgdir, curproc);       // OLD address space DESTROYED
```

If `exec` had just kept the `argv` pointers from the caller, those pointers would refer to
VAs in the **old, now-freed page table**. By the time `main(argc, argv)` runs in the new
program, those addresses would be unmapped — instant page fault.

**Virtual addresses are not portable across address space switches.** A VA is just an index
into one specific page table. Switch the page table, and that VA means something completely
different (or nothing at all).

---

### The Timeline

```
1. Parent calls exec("ls", argv)
   → argv strings live at some VA in the parent's (old) address space.

2. exec() runs as a syscall — kernel mode, but CR3 still points to old page table.
   argv[0], argv[1] are still valid and readable at this point.

3. exec() builds a brand-new pgdir and loads the ELF binary into it.

4. exec() copies the argument strings INTO the new address space's stack via copyout().
   copyout(new_pgdir, dest_va, argv[i], len)
   → reads from old address space (still active), writes into new pgdir.
   The strings now exist in the new process's memory, at new VAs.

5. exec() calls freevm(oldpgdir) — old address space gone.

6. esp is set to point at the new stack.
   When main(argc, argv) runs, argv points into the NEW stack — fully valid.
```

The kernel is the only entity that can do step 4 — reading from one address space and writing
into another simultaneously — because kernel code accesses memory through the fixed
`P2V`/`V2P` offset, not through the user page table.

---

### Stack Layout After `exec`

```c
// exec.c: what gets pushed
ustack[0] = 0xffffffff;        // fake return address (exec never "returns")
ustack[1] = argc;
ustack[2] = sp - (argc+1)*4;  // pointer to the argv[] pointer array
ustack[3+i] = sp_of_argv_i;   // VAs of each string on the stack
ustack[3+argc] = 0;            // null terminator
```

Final stack layout (high → low addresses):

```
┌────────────────────┐  ← sz (top of stack page)
│  "ls\0"            │  ← string bytes written by copyout
│  "-l\0"            │
├────────────────────┤
│  argv[0] → "ls\0"  │  ← pointer into stack above
│  argv[1] → "-l\0"  │
│  argv[2] = NULL    │
├────────────────────┤
│  ptr to argv[0]    │  ← this is the argv passed to main
│  argc = 2          │
│  0xffffffff        │  ← fake return PC
└────────────────────┘  ← esp, where main() begins executing
```

`main(int argc, char **argv)` finds `argc` and `argv` exactly where the C calling convention
expects them on the stack. Everything is self-contained in the new address space.

---

### The General Principle

Any syscall that replaces the process image must copy all inputs **before** destroying the old
image. The window between "old address space still readable" and "new address space committed"
is where `exec` does all its copying. This is not specific to xv6 — the POSIX `execve` syscall
on Linux does the same thing for the same reason.

---

---

## Part 7: Why Test 2 is Fragile

### What the test does

`check.sh` runs `memtest2`, greps for lines matching `Passed` or `((P))`, and `diff`s the
result against `out_lab4_2`:

```
((P)) id: 1, state: 2, rss: 12288
((P)) id: 2, state: 2, rss: 16384
((P)) id: 3, state: 4, rss: 1433600   ← RUNNING
((P)) id: 4, state: 2, rss: 974848    ← SLEEPING
((P)) id: 1, state: 2, rss: 12288
((P)) id: 2, state: 2, rss: 16384
((P)) id: 3, state: 2, rss: 1396736   ← SLEEPING
((P)) id: 4, state: 4, rss: 1400832   ← RUNNING
Memtest2 Passed!
```

`print_rss()` in `proc.c` is a snapshot — it prints the state of every non-UNUSED process at
the exact moment the syscall runs, while holding `ptable.lock`.

---

### Problem 1: State values are timing-sensitive

From `proc.h:35`:
```
UNUSED=0, EMBRYO=1, SLEEPING=2, RUNNABLE=3, RUNNING=4, ZOMBIE=5
```

The expected output hardcodes `state: 4` (RUNNING) and `state: 2` (SLEEPING) for specific
PIDs. Here is what each state *should* be:

- **pid 1** (init): in `wait()` → SLEEPING=2. Reliable.
- **pid 2** (sh): in `wait()` → SLEEPING=2. Reliable.
- **pid 3** (memtest2 parent): calling `getrss()` right now → RUNNING=4. This is reliable
  *only because* the currently-executing process is always RUNNING.
- **pid 4** (memtest2 child): called `sleep(100)` before its allocations → SLEEPING=2.
  **This is the fragile one.**

pid 4 is expected to be SLEEPING when the parent calls `getrss()`. This is true if:
1. The child has entered `sleep(100)` before the parent finishes its 100 allocations and calls
   `getrss()`. The `sleep(100)` buys time, but under a different scheduler tempo (e.g., the
   parent gets many fewer timeslices), the child could already be RUNNABLE or even RUNNING by
   the time the snapshot is taken.

In the second snapshot, pid 3 is expected to be SLEEPING (parent is in `wait()`) and pid 4
RUNNING (child calls `getrss()`). The RUNNING=4 for the caller is always correct, but pid 3
being SLEEPING=2 vs RUNNABLE=3 depends on whether the scheduler has moved it from `wait()`'s
sleep queue to the run queue between the snapshot and the actual scheduling event. Under
different host machine loads, QEMU timing, or if run on multi-CPU, pid 3 could show as
RUNNABLE=3 instead.

---

### Problem 2: RSS values are semi-deterministic but fragile

RSS values depend on exactly how many pages get swapped out and when. The victim selection
(`get_victim_proc` picks highest RSS) is deterministic given the same sequence of allocations,
but:

- The exact number of pages in physical memory before memtest2 starts can vary (init.c
  version affects this — the lab spec explicitly says "we use a different init.c in the
  autograder hence the rss values differ slightly").
- Page eviction order affects how many pages of the parent vs child end up in swap, which
  changes their RSS at snapshot time.
- The autograder's `out_lab4_2` already accounts for their version of init.c (pid 2 rss is
  `16384` there vs `20480` in the manual run output in `lab4.md`).

---

### Problem 3: The diff is exact

```bash
diff -iZwB <(cat out_lab4_$t) <(cat res_lab4_$t)
```

`-i` = case insensitive, `-Z` = ignore trailing whitespace, `-w` = ignore all whitespace,
`-B` = ignore blank lines. Despite these flags, **the numbers must match exactly**. Any
difference in a single state value or RSS number causes the test to FAIL, even if your swap
implementation is functionally correct.

---

### Summary of fragility

| Field | Reliable? | Reason |
|-------|-----------|--------|
| `state` of the calling process | Yes | Always RUNNING=4 |
| `state` of init/sh in wait() | Mostly | Could briefly be RUNNABLE=3 |
| `state` of sleeping child | Fragile | Depends on relative scheduling speed |
| RSS of init/sh | Depends on init.c version | Autograder uses different init.c |
| RSS of memtest2 processes | Semi-deterministic | Depends on swapping order |

The test was likely captured from a single run on the grader's machine and hardcoded. If your
implementation is correct and passes `Memtest2 Passed!` but fails the autograder diff, this is
the most likely reason.

---

---

## Part 8: TLB Flushing and Page Swapping

### What is the TLB?

The **Translation Lookaside Buffer** (TLB) is a hardware cache inside the CPU that stores
recent VA→PA translations. Without it, every memory access would require two extra memory reads
(one for the PDE, one for the PTE). With the TLB, the CPU skips the page table walk for cached
entries.

The TLB is **not automatically coherent** with the page table. If you modify a PTE in memory,
the CPU may still have the old translation cached. You must explicitly invalidate the TLB entry.

---

### The Rule: When must you flush the TLB?

**Flush required** — when you make a cached mapping *less restrictive or invalid*:

| Change to PTE | TLB flush needed? | Why |
|---|---|---|
| Clear `PTE_P` (unmap a page) | **YES** | Stale TLB says page is present; CPU will use it instead of faulting |
| Change physical address (remap) | **YES** | Stale TLB points to old physical page |
| Reduce permissions (e.g., remove write) | **YES** | Stale TLB allows the old access |
| Add a new mapping (was unmapped) | No | No stale entry exists; TLB only caches valid mappings |
| Increase permissions | No | The stale entry is more restrictive, will fault → re-read PTE |

The TLB only caches **valid** translations (entries where `PTE_P=1`). It never caches a
not-present entry. So after swap-out, the pre-existing TLB entry (PTE_P=1, pointing to the
old physical frame) is stale and dangerous.

---

### The swap-out bug: stale TLB after clearing PTE_P

In `swap_out_page`:

```c
uint flags = (PTE_FLAGS(*page) & ~PTE_P) | PTE_SO;
*page = (blockno << PTXSHIFT) | flags;   // PTE_P cleared in page table memory
kfree(va);                                // physical page returned to free list
```

The page table in memory now says `PTE_P=0`. But the TLB may still hold the old entry saying
`PTE_P=1`, physical frame = the just-freed page.

If anything accesses that VA before the TLB is flushed:
- The TLB hit bypasses the page table walk entirely.
- The CPU accesses the old physical frame — which has now been freed, and may have been
  reallocated to something completely different.
- No page fault is triggered. **Silent memory corruption.**

---

### When does this actually matter in xv6?

The victim process for swap-out is selected by `get_victim_proc()` (highest RSS). There are
two cases:

**Case A: victim ≠ current process**

The current process's page table is loaded in CR3. The TLB holds translations for the current
process. The victim is a *different* process — on a single-CPU machine, its TLB entries were
flushed when the scheduler last switched away from it (loading CR3 flushes the TLB on x86).
So the victim's swapped-out VA has no TLB entry. **No flush needed for single-CPU.**

**Case B: victim == current process**

`get_victim_proc()` can return the current process if it has the highest RSS. This happens
naturally — the process calling `malloc()` is growing its memory, so it likely has a large RSS.
`kalloc()` fails, calls `swap_out_victim_page()`, which evicts one of its own pages. The
current process's page table is in CR3, and the TLB has entries for its pages, including the
one just evicted. **A flush is required here.**

---

### How to flush the TLB in xv6

**Option 1: Reload CR3** (flushes entire TLB)

```c
// x86.h provides lcr3() and rcr3()
lcr3(rcr3());   // read CR3, write it back — flushes everything
```

Or equivalently, since we always know the current process's pgdir:

```c
lcr3(V2P(myproc()->pgdir));
```

**Option 2: `invlpg`** (flush single page — more efficient)

```c
// invalidate TLB entry for a specific virtual address
static inline void invlpg(void *va) {
    asm volatile("invlpg (%0)" : : "r" (va) : "memory");
}
invlpg((void*)PGROUNDDOWN(va));
```

xv6 doesn't define `invlpg` by default (it's not in `x86.h`), but you can add it.

---

### Why your swap implementation likely works anyway

On xv6 running in QEMU with a single CPU:

1. `swap_out_victim_page` is called from `kalloc()`, which is always called in kernel mode.
2. In kernel mode, between any two instructions, there is no other process running.
3. After `swap_out_page` clears `PTE_P` and frees the frame, `kalloc()` retries and returns
   a new frame to the caller.
4. The caller (e.g., `allocuvm`) maps the new frame at a *different* VA, then returns to user
   mode.
5. The swap-out VA is only accessed again when the process faults on it (swap-in). At that
   point, the stale TLB entry still points to the old physical frame.

**Here is the actual risk window:** if the old physical frame (now on the free list) gets
reallocated and mapped to a *different* VA before the stale TLB entry is evicted, and then the
process accesses the swapped-out VA, the TLB hit would give it access to another process's or
kernel's data. In practice with the test workload this race doesn't surface — but it is a
real correctness bug.

---

### The correct fix

Add a TLB flush at the end of `swap_out_page`, scoped to the victim's address space:

```c
void swap_out_page(pte_t *page) {
    // ... existing code ...

    uint flags = (PTE_FLAGS(*page) & ~PTE_P) | PTE_SO;
    *page = (blockno << PTXSHIFT) | flags;
    kfree(va);

    // Flush TLB if we evicted from the currently-active address space
    if (myproc() && myproc() == get_victim_proc_last()) {
        lcr3(rcr3());
    }
}
```

Or more simply — always flush, since the cost is negligible compared to the disk I/O:

```c
    kfree(va);
    lcr3(rcr3());   // flush TLB unconditionally
```

For `swap_in_page`, **no flush is needed** because you are *adding* a mapping (VA was
`PTE_P=0`, so nothing was in the TLB to begin with). The CPU will take a TLB miss, walk the
page table, find the new valid PTE, cache it, and proceed correctly.

---

### Multi-CPU note (TLB shootdown)

On a multi-CPU system, flushing your own TLB is not enough. If another CPU is running the
victim process, it has its own TLB with its own stale entry. You'd need a **TLB shootdown**
— sending an IPI (inter-processor interrupt) to all CPUs running the victim process, telling
them to flush that entry. xv6 does not implement TLB shootdown, which is another reason swap
is only safe on the single-CPU QEMU default.

---

---

## Part 9: Hardware Interrupts During Syscalls

### The short answer

**Hardware interrupts are ENABLED during syscalls.** Your memory had it backwards. It is
hardware interrupt handlers that disable further hardware interrupts — not the other way around.

---

### The mechanism: trap gates vs interrupt gates

The x86 IDT has two relevant gate types. The difference is one bit — `istrap` in `SETGATE`:

```c
// mmu.h comment:
// interrupt gate clears FL_IF, trap gate leaves FL_IF alone
#define SETGATE(gate, istrap, ...)
  (gate).type = (istrap) ? STS_TG32 : STS_IG32;
```

When the CPU enters a handler:
- **Interrupt gate** (`istrap=0`): CPU automatically clears `FL_IF` (the interrupt flag in
  `%eflags`). Hardware interrupts are disabled for the duration of the handler.
- **Trap gate** (`istrap=1`): CPU does NOT touch `FL_IF`. Hardware interrupts remain enabled.

Now look at `tvinit()`:

```c
// ALL 256 vectors — interrupt gates (istrap=0) → IF cleared on entry
SETGATE(idt[i], 0, SEG_KCODE<<3, vectors[i], 0);

// T_SYSCALL only — trap gate (istrap=1) → IF left alone
SETGATE(idt[T_SYSCALL], 1, SEG_KCODE<<3, vectors[T_SYSCALL], DPL_USER);
```

So:
- **Timer, disk, keyboard interrupts** → interrupt gate → IF cleared → no nested hardware
  interrupts while handling.
- **Syscall (`int 0x40`)** → trap gate → IF unchanged → hardware interrupts fire freely
  throughout the entire syscall execution.

---

### What this means for malloc → sbrk → allocuvm → kalloc

```
User process: malloc(4096)
  → umalloc.c calls sbrk() when heap is exhausted
    → INT 0x40 (trap gate — IF still set)
      → sys_sbrk() → growproc() → allocuvm() → kalloc()
             ↑               ↑             ↑
         timer fires?    timer fires?  timer fires?
         YES             YES           only if not holding kmem.lock
```

The timer interrupt can fire at any point during the syscall. When it does:

1. CPU pushes `%eflags`, `%cs`, `%eip` onto the kernel stack and jumps to the timer handler.
2. The timer handler (interrupt gate) clears IF — no nested timer interrupts.
3. `ticks++`, `wakeup(&ticks)` — potentially makes sleeping processes RUNNABLE.
4. `yield()` is called if needed — the scheduler runs, switches to another process.
5. Eventually the original process is rescheduled, resumes exactly where it was interrupted.

This is completely safe because:
- All shared kernel data structures (`kmem`, `ptable`, etc.) are protected by spinlocks.
- `acquire()` calls `pushcli()` which disables interrupts for the critical section.
- So interrupts are only suppressed in the narrow windows around spinlock-protected data.

---

### The interrupt suppression map

```
syscall entry (trap gate)
│
├── IF=1  ← interrupts still on, process can be preempted here
│
├── acquire(&kmem.lock)     ← pushcli() → IF=0
│     kalloc free list ops
│   release(&kmem.lock)     ← popcli() → IF=1
│
├── IF=1  ← preemptible again
│
├── acquire(&ptable.lock)   ← pushcli() → IF=0
│     scheduler/sleep ops
│   release(&ptable.lock)   ← popcli() → IF=1
│
└── syscall return → user mode
```

`pushcli`/`popcli` are reference-counted — nested acquires don't re-enable interrupts until
the outermost `popcli`. This prevents the case where an inner lock release accidentally
re-enables interrupts while an outer lock is still held.

---

### Why trap gate for syscalls?

The design choice is intentional. If the syscall used an interrupt gate (disabling interrupts
for the entire syscall duration), then a slow syscall — like `read()` waiting for disk I/O —
would block all hardware interrupts on that CPU for its entire duration. The timer wouldn't
fire, other processes couldn't be scheduled, and the system would freeze.

By using a trap gate, the kernel remains preemptible during syscalls. A process doing a long
`read()` can be scheduled away mid-syscall, the timer ticks normally, other processes run, and
when disk I/O completes the process is made RUNNABLE again.

---

---

## Part 10: sbrk(-n) then sbrk(+n) — Page Table State

### What sbrk(-n) does

`sbrk(-n)` → `growproc(-n)` → `deallocuvm(pgdir, sz, sz-n)`.

For each page VA in the freed range, `deallocuvm` does one of:

```c
if (*pte & PTE_P) {
    kfree(P2V(PTE_ADDR(*pte)));
    *pte = 0;              // physical page freed, PTE zeroed
} else if (*pte & PTE_SO) {
    mark_swap_slot_free(blockno);
    *pte = 0;              // swap slot freed, PTE zeroed
}
// if pte == 0 (no page table for this PDE): skip the entire 4MB block
```

**Crucially: `deallocuvm` does NOT free the page table page itself.** It only zeroes the
individual PTEs within it. The page table page (a 4KB physical page holding 1024 PTEs) stays
allocated. Only `freevm()` (called at process death) frees page table pages.

After `sbrk(-2*PGSIZE)` on a process with 5 pages:

```
pde[0] → page table (still allocated, not freed)
    pte[0] → PTE_P=1  (VA 0x0000 — untouched, below new sz)
    pte[1] → PTE_P=1  (VA 0x1000 — untouched)
    pte[2] → PTE_P=1  (VA 0x2000 — untouched)
    pte[3] → 0x00000000  ← kfree'd and zeroed
    pte[4] → 0x00000000  ← kfree'd and zeroed
```

`proc->sz` is updated to the new lower value.

---

### What sbrk(+n) does after shrinking

`allocuvm(pgdir, sz, sz+n)` calls `walkpgdir(pgdir, va, 1)` for each new VA.

`walkpgdir` checks the PDE first. If the page table page still exists (it does — `deallocuvm`
didn't free it), `walkpgdir` reuses it and returns a pointer to the (currently zero) PTE.
`allocuvm` then overwrites it with a fresh mapping:

```c
*pte = V2P(mem) | PTE_W | PTE_U | PTE_P;
```

The zero PTE is replaced. The new physical page is independent of whatever lived there before.

---

### The resulting state: why traversal cannot stop at zero PTEs

Consider a sequence that creates genuine gaps:

```
sbrk(+6*PGSIZE)       → VAs [0, 6*PGSIZE) mapped, proc->sz = 6*PGSIZE
write to all 6 pages
swap evicts VA 0x2000  → pte[2]: PTE_P=0, PTE_SO=1 (non-zero, has block number)
sbrk(-1*PGSIZE)        → VA 0x5000 freed, pte[5] = 0, proc->sz = 5*PGSIZE
sbrk(+2*PGSIZE)        → VAs 5 and 6 freshly mapped, proc->sz = 7*PGSIZE
```

Final page table state:

```
pte[0] → PTE_P=1              (present)
pte[1] → PTE_P=1              (present)
pte[2] → PTE_SO=1, PTE_P=0   (swapped out — non-zero, but not present)
pte[3] → PTE_P=1              (present)
pte[4] → PTE_P=1              (present)
pte[5] → PTE_P=1              (freshly mapped)
pte[6] → PTE_P=1              (freshly mapped)
```

A traversal that stops at the first `PTE_P=0` (pte[2]) would miss pte[3] through pte[6].
A traversal that stops at the first zero entry would also miss everything after pte[2] since
pte[2] is non-zero (it has PTE_SO and a block number).

**The only safe traversal is to check all entries up to `NPDENTRIES`/`NPTENTRIES`,
or bound by `PDX(proc->sz)` as an optimization — never stop on a null/non-present entry.**

---

### The PDE null fast-path

`deallocuvm` has an important optimization:

```c
pte = walkpgdir(pgdir, (char*)a, 0);  // alloc=0: don't create page tables
if(!pte)
    a = PGADDR(PDX(a) + 1, 0, 0) - PGSIZE;  // skip entire 4MB
```

`walkpgdir` returns null when the PDE itself is zero — no page table was ever allocated for
that 4MB range. This means there are genuinely no PTEs there, so `deallocuvm` jumps to the
next PDE boundary. This is a legitimate fast-path skip — different from a zero PTE inside an
existing page table.

The same logic applies in `get_victim_page`:

```c
if (pde[i] & PTE_P) {    // PDE not present → no page table → nothing to evict here
    pte_t *pte = P2V(PTE_ADDR(pde[i]));
    for (...) { ... }
}
// else: skip this PDE entirely — correct
```

Skipping a null PDE is always safe. Skipping a null PTE within an existing page table is not.

---

---

## Part 11: sbrk(-n) on a Swapped-Out Page — Is the Swap Slot Freed?

**Yes — `deallocuvm` handles this correctly.** The three-way branch in `deallocuvm` covers
every possible PTE state:

```c
if (!pte)
    a = PGADDR(PDX(a) + 1, 0, 0) - PGSIZE;  // no page table → skip 4MB block

else if (*pte & PTE_P) {                      // page is in physical memory
    p->rss -= PGSIZE;
    kfree(P2V(PTE_ADDR(*pte)));
    *pte = 0;

} else if (*pte & PTE_SO) {                   // page is on disk
    uint blockno = *pte >> PTXSHIFT;
    mark_swap_slot_free(blockno);              // ← swap slot freed
    *pte = 0;
}
// else: PTE is 0 → never mapped or already freed → nothing to do
```

If a page was swapped out and then `sbrk(-n)` covers its VA, the `PTE_SO` branch runs:
the swap slot is freed and the PTE is zeroed. No leak.

---

### The RSS subtlety

Notice that the `PTE_SO` branch does **not** decrement `rss`, while the `PTE_P` branch does.
This is intentional:

- RSS tracks **resident** pages — pages currently in physical memory.
- A swapped-out page is not resident, so it was already removed from RSS at swap-out time
  (`swap_out_victim_page` does `victim_proc->rss -= PGSIZE` before calling `swap_out_page`).
- By the time `sbrk(-n)` hits the `PTE_SO` branch, that page's contribution to RSS is already
  gone. Decrementing again would corrupt the RSS counter.
