### OS Lecture-4 (Processes)



System Calls-> Processes ask OS to do work for them



code segment register has segment selector of which top 13 bits index into GDT to give base address together with eip it provides actual address



GDT entry means segment descriptor



kalloc() gives new physical page , callable after kinit1

kinit1(maps only 4MB in VM)->kvmalloc(maps full PM to VM and removes identity mapping ,allocates a page for the page directory)->setupkvm(fill page dir entries by iterating over the kmap\[] array and calls mappages for each region)->switchkvm(load the new page table into CR3)->kinit2(adds all remaining physical memory (from 4 MB up to PHYSTOP) to the free list)



SETTING UP PROCESSES



userinit()->allocproc()->setupkvm(gives the process its own page directory)->inituvm(allocate 1 page for user program)

