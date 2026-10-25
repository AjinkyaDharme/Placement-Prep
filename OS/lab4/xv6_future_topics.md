# xv6 — Possible Next Lab Topics: COW Fork & Demand Paging

---

## Topic 1: Copy-on-Write Fork

### The Problem with Current fork()

`fork()` in xv6 calls `copyuvm()`, which physically copies **every single page** of the parent
into a fresh set of physical pages for the child. If the parent has 300 pages, `copyuvm` calls
`kalloc()` 300 times and copies 300 × 4KB = 1.2MB of data.

The vast majority of `fork()` calls are immediately followed by `exec()` — the shell forks,
the child calls `exec("ls", ...)`, and all those copied pages are thrown away instantly. This
is pure waste.

**Copy-on-Write (COW)** fixes this: after `fork()`, parent and child **share** all physical
pages. Pages are only physically copied when one of them actually **writes** to a shared page.
If `exec()` follows immediately, no copying ever happens.

---

### The Key Insight: Page Faults as a Lazy Copy Mechanism

The hardware enforces writes via the `PTE_W` bit. If you mark a page read-only in the PTE,
any write to it triggers a `T_PGFLT` page fault. COW exploits this:

1. After `fork()`, mark all shared pages **read-only** in both parent and child PTEs.
2. When either process writes to a shared page, a page fault fires.
3. The fault handler checks: "is this a COW page?" If yes, allocate a new physical page, copy
   the content, mark the new page writable, and resume. The write then succeeds.

---

### What Needs to Change

#### 1. Reference counting per physical page

Currently `kfree` unconditionally returns a page to the free list. With COW, two processes
may point to the same physical page — you must not free it until the *last* reference drops.

Add a reference count array in `kalloc.c`:

```c
// indexed by physical page frame: pa / PGSIZE
int pageref[PHYSTOP / PGSIZE];

// helpers (must be called with kmem.lock held, or make atomic)
void kref_inc(char *v)  { pageref[V2P(v) / PGSIZE]++; }
void kref_dec(char *v)  { pageref[V2P(v) / PGSIZE]--; }
int  kref_get(char *v)  { return pageref[V2P(v) / PGSIZE]; }
```

- `kalloc()`: set `pageref[frame] = 1` before returning.
- `kfree(v)`: decrement first; only add to free list if the count reaches 0.

```c
void kfree(char *v) {
    // ... existing checks ...
    if (--pageref[V2P(v) / PGSIZE] > 0)
        return;          // still referenced by someone else — don't free
    memset(v, 1, PGSIZE);
    r = (struct run*)v;
    r->next = kmem.freelist;
    kmem.freelist = r;
}
```

#### 2. A new PTE flag: `PTE_COW`

x86 PTE bits 9–11 are reserved for OS use. Add to `mmu.h`:

```c
#define PTE_COW   0x200   // bit 9 — Copy-on-Write shared page
```

`PTE_SO = 0x008` (bit 3) is already used by lab4 for swap. `PTE_COW = 0x200` (bit 9) is safe.

#### 3. Modified `copyuvm()` — share instead of copy

Current `copyuvm` allocates new pages and copies content. COW version instead:
- Walks parent's page table.
- For each present page: increments its refcount, marks both parent and child PTE as
  read-only (`~PTE_W`) and COW (`PTE_COW`).
- Installs the *same* physical address in the child's PTE.

```c
pde_t* copyuvm_cow(pde_t *pgdir, uint sz) {
    pde_t *d;
    pte_t *pte;
    uint pa, i, flags;

    if((d = setupkvm()) == 0)
        return 0;

    for(i = 0; i < sz; i += PGSIZE) {
        if((pte = walkpgdir(pgdir, (void*)i, 0)) == 0)
            panic("copyuvm_cow: pte missing");
        if(!(*pte & PTE_P))
            panic("copyuvm_cow: page not present");

        pa = PTE_ADDR(*pte);
        flags = PTE_FLAGS(*pte);

        // Mark the parent's PTE as read-only + COW
        *pte = pa | (flags & ~PTE_W) | PTE_COW;

        // Child gets same physical page, also read-only + COW
        kref_inc(P2V(pa));
        if(mappages(d, (void*)i, PGSIZE, pa, (flags & ~PTE_W) | PTE_COW) < 0)
            goto bad;
    }

    // Flush parent's TLB — PTE_W was cleared for its pages
    lcr3(rcr3());
    return d;

bad:
    freevm(d, myproc());
    return 0;
}
```

Call this from `fork()` instead of `copyuvm()`.

#### 4. Modified page fault handler in `trap.c`

The existing `T_PGFLT` handler calls `swap_in_page()`. Now you need to distinguish between
two kinds of faults:

- **Swap fault**: `PTE_SO` set — page is on disk, swap it in (existing lab4 code).
- **COW fault**: `PTE_COW` set, `PTE_P` set, `PTE_W` not set — write to shared page.

The x86 page fault error code (in `tf->err`) has:
- Bit 0: 0 = page not present, 1 = protection violation
- Bit 1: 0 = read, 1 = write
- Bit 2: 0 = kernel, 1 = user

A COW fault will have `err & 0x2` (write) and `err & 0x1` (protection violation, page IS
present but not writable).

```c
case T_PGFLT: {
    uint va = PGROUNDDOWN(rcr2());
    struct proc *p = myproc();
    pte_t *pte = walkpgdir(p->pgdir, (void*)va, 0);

    if(pte && (*pte & PTE_SO)) {
        // Swap fault — page was evicted to disk
        swap_in_page();

    } else if(pte && (*pte & PTE_P) && (*pte & PTE_COW)
              && (tf->err & 0x2)) {
        // COW fault — write to a shared read-only page
        uint pa = PTE_ADDR(*pte);
        char *old_va = P2V(pa);

        if(kref_get(old_va) == 1) {
            // We are the only one left — just make it writable, no copy needed
            *pte = (*pte & ~PTE_COW) | PTE_W;
        } else {
            // Other process still shares this page — make a private copy
            char *new_page = kalloc();
            if(new_page == 0)
                panic("COW: out of memory");
            memmove(new_page, old_va, PGSIZE);
            kfree(old_va);          // drops refcount on old page
            uint flags = (PTE_FLAGS(*pte) & ~PTE_COW) | PTE_W;
            *pte = V2P(new_page) | flags;
        }
        lcr3(rcr3());              // flush TLB — PTE changed

    } else {
        // Genuine bad fault
        cprintf("unexpected page fault pid=%d va=%x err=%x\n",
                p->pid, rcr2(), tf->err);
        p->killed = 1;
    }
    lapiceoi();
    break;
}
```

#### 5. `deallocuvm` and `freevm` — use kfree which now ref-counts

No change needed to `deallocuvm` logic — it already calls `kfree`. Since `kfree` now only
frees when refcount hits 0, calling it on a COW-shared page correctly just decrements the
count without freeing. The page is freed only when the last process releases it.

---

### RSS Accounting for COW

After COW fork, the child shares pages but doesn't own them. RSS tracking gets subtle:

- One approach: count shared pages in both parent and child RSS (they both have them resident).
- Another: only count pages the process exclusively owns. Requires checking `kref_get`.

The simpler and more standard approach is to count all present pages in RSS regardless of
sharing — this is what Linux does (RSS counts physical pages mapped, even if shared).

---

### Summary of changes

| File | Change |
|------|--------|
| `kalloc.c` | Add `pageref[]` array; modify `kalloc`/`kfree`; add `kref_inc`/`kref_get` |
| `mmu.h` | Add `#define PTE_COW 0x200` |
| `vm.c` | Replace `copyuvm` body with COW version; update `deallocuvm` if needed |
| `trap.c` | Add COW branch in `T_PGFLT` handler before swap branch |
| `defs.h` | Declare `kref_inc`, `kref_dec`, `kref_get` |

---

---

## Topic 2: Demand Paging — Is it Already Covered by Lab 4?

### What lab 4 actually implements (Swap Paging)

Lab 4 implements **swap paging**: a page that was previously loaded into physical memory gets
evicted to disk, and brought back on fault. The page's lifecycle is:

```
Physical memory → (swap out) → Disk → (swap in on fault) → Physical memory
```

The page **always starts in physical memory**. `allocuvm` still calls `kalloc()` eagerly —
every page is allocated a physical frame the moment the virtual address range is created.

### What demand paging is

**Demand paging** is about the *initial* allocation. Instead of giving a page a physical frame
when the virtual address is mapped, you defer it until the page is first *accessed*:

```
Virtual mapping created (no physical frame) → (first access) → fault → allocate frame → resume
```

The page **starts with no physical backing at all**. There is no prior physical frame to evict.
The page table has a PTE installed, but with `PTE_P=0` and a new flag indicating "demand zero"
(to be distinguished from "swapped out").

### The critical difference

| | Swap paging (Lab 4) | Demand paging |
|---|---|---|
| When is the page first backed? | At `allocuvm` time | Only when first accessed |
| What does `allocuvm` do? | Calls `kalloc()`, installs PTE_P=1 | Installs stub PTE, PTE_P=0, no kalloc |
| What triggers the page fault? | Accessing an evicted page | Accessing a *never-materialized* page |
| What does the fault handler do? | Read from disk, install PTE | `kalloc()`, zero page, install PTE |
| Is anything on disk? | Yes — the evicted content | No — it's a fresh zero page |

So **lab 4 does NOT cover demand paging**. They are complementary mechanisms. A real OS uses
both: demand paging defers the initial allocation, swap paging handles eviction under pressure.

---

### How a demand paging question could be framed

**Option A — Pure demand paging (replace eager allocation):**

> "Modify `allocuvm` to not allocate physical pages immediately. Instead, install a PTE with
> `PTE_P=0` and a new flag `PTE_DEMAND=1`. Handle the resulting page fault in `trap.c` to
> allocate a zeroed physical page on first access."

This requires:
- A new flag, e.g. `PTE_DEMAND = 0x400` (bit 10 — another OS-available bit).
- `allocuvm` installs `0 | PTE_DEMAND | PTE_U` (no physical address, no PTE_P).
- The fault handler checks the three cases: swap (`PTE_SO`), demand (`PTE_DEMAND`), or COW.
- For `PTE_DEMAND`: `kalloc()`, `memset(page, 0, PGSIZE)`, install PTE_P=1.
- `deallocuvm` needs a fourth branch: if `PTE_DEMAND` set and `PTE_P=0`, just zero the PTE
  (no physical page to free, no swap slot to release).

**Option B — Demand paging layered on top of lab 4 swap:**

> "Currently `allocuvm` eagerly allocates physical pages. This causes `fork()` + `exec()` to
> waste memory allocating pages the child immediately discards. Implement demand paging so that
> pages are only materialized on first access. Your implementation must coexist with the
> existing swap mechanism."

This is harder — the fault handler now has three possible causes for a `PTE_P=0` fault:
1. `PTE_SO=1`: page was swapped out → fetch from disk (existing lab 4 code).
2. `PTE_DEMAND=1`: page was never materialized → `kalloc()` + zero + install.
3. Neither: genuine segfault → kill process.

**Option C — Demand paging for `exec` only (zero-copy exec):**

> "Currently `exec` calls `allocuvm` which eagerly allocates pages for the program text and
> data. Modify `exec` to use demand paging for the ELF segments — pages should only be loaded
> from the ELF file when first accessed."

This is the most realistic and interesting variant. It requires:
- Instead of `loaduvm` (which reads ELF into memory), install demand PTEs that encode the
  file inode and offset.
- The fault handler reads the correct ELF segment on first access.
- This is essentially how Linux's `mmap` + demand paging works for executables.
- Harder to implement cleanly in xv6's fault handler, but very instructive.

---

### Fault handler structure with all three mechanisms

If both lab 4 swap and demand paging were required simultaneously, `trap.c` would look like:

```c
case T_PGFLT: {
    uint va = PGROUNDDOWN(rcr2());
    pte_t *pte = walkpgdir(myproc()->pgdir, (void*)va, 0);

    if(!pte || !(*pte & (PTE_SO | PTE_DEMAND | PTE_COW))) {
        // No known reason for this fault — bad address
        myproc()->killed = 1;

    } else if(*pte & PTE_SO) {
        swap_in_page();                  // existing lab 4 code

    } else if(*pte & PTE_DEMAND) {
        char *mem = kalloc();
        memset(mem, 0, PGSIZE);
        uint flags = (PTE_FLAGS(*pte) & ~PTE_DEMAND) | PTE_P;
        *pte = V2P(mem) | flags;
        myproc()->rss += PGSIZE;

    } else if(*pte & PTE_COW && tf->err & 0x2) {
        // ... COW handling as above ...
    }
    lapiceoi();
    break;
}
```

---

### Why demand paging is a natural next question

Lab 4 teaches you:
- The `T_PGFLT` handler dispatches on PTE flags (`PTE_SO`).
- `allocuvm` calls `kalloc` and installs PTEs.
- `swap_in_page` allocates memory and fixes up a PTE.

Demand paging reuses **all** of these concepts but in the *opposite direction* — instead of
restoring a page from disk, you materialize a fresh page from nothing. The question would test
whether you understand:
1. That `PTE_P=0` does not always mean "swapped out".
2. How to add a new PTE flag and dispatch on it in the fault handler.
3. The difference between "this page was in memory before" and "this page has never existed
   in physical memory".
4. How RSS should be updated (demand pages don't count until faulted in).

This makes it a perfect follow-up to lab 4 — same infrastructure, new semantics.
