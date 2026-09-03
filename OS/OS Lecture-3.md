### OS Lecture-3(Interrupts)



Device has

a)Status/Control Reg (ready/busy/error)

b)Command Reg (read/write/reset)

c)Data Reg (where data is read/written)

These Reg are accessed via PMIO/MMIO



Polling(busy waiting)---> while ((inb(0x1F7) \& 0xC0) != 0x40)

CPU keeps checking device status(wastes CPU cycles not good)



###### Interrupts

1)Device sends an interrupt that it is ready

2)CPU stops execution and jumps to interrupt handler

3)But polling becomes good when device responds very fast as interrupt requires overhead(setup,cntxt switch,handler overhead)



###### >>>DMA

   1)Device transfer data to RAM without CPU involvement

   2)Data register is used to configure DMA

   3)no need of--->insl(0x1F0, dst, SECTSIZE/4)



The physical hardware and its device controller do the actual I/O work while your thread waits.
The hard drive, SSD, or network card physically moves the data.

Your thread asks the operating system to read or write data.
The operating system passes this request to the device driver, which commands the hardware.
Because hardware is very slow compared to the CPU, the operating system pauses your thread and does a context switch to run a different thread.
The hardware works on its own. It often uses DMA (Direct Memory Access), a feature that lets the hardware move data straight into the computer's memory without help from the CPU.
When the hardware finishes, it sends an electrical signal called an interrupt to the CPU. The operating system wakes your thread up and puts it back in line to run.


Process Scheduling
Definition: The operating system decides which program gets loaded into memory and gets access to the CPU.Memory Boundary: Each process gets its own private virtual memory space, page tables, and file descriptors.Context Switch: High cost. The CPU must flush caches and swap out entire memory maps to load a new process.

Thread Scheduling
Definition: The operating system decides which specific path of execution inside a process gets CPU time next.Memory Boundary: Threads share the exact same memory space, code, and resources of their parent process.Context Switch: Low cost. The CPU only needs to swap out registers and stack pointers, keeping the memory map intact.


###### >>>APIC

   1)Every CPU core has its own Local APIC(LAPIC)

   2)PICs are not allowed to interrupt

   3)Process--

 	a)OS sets up IDT in RAM

 	b)(Indexed by interrupt vector number(8 bits))entry tells CS:EIP

 	c)IV arrives-->CPU indexes IDT-->Reads offset \& Seg Selector-->Seg Selector indexes GDT/LDT-->Base+Offset=handler addr.-->CPU jumps there

 	d)Hardware pushes EFLAGS/CS/EIP of before interrupt-->LAPIC gives interrupt number-->IDT lookup(now we know handler's cs\&eip)-->jump to handler(vector stub)-->push error code \& trap no-->(push)saves registers-->C handler runs-->restore stack(delete trap frame)







### OS Lecture-4(Hard Disk Drive \& Buffer Cache)



1)CHS addressing-->LBA addressing(disk controller converts it into CHS style)

2)Different scheduling algorithms to avoid seek time

3)RAID(redundant array of inexpensive disks)-->many disks work together but expose as single disk(parallel disks increase throughput,avoid disk failure,capacity increase)

###### 4)Buffer Cache

 	a)keep recent disk blocks in memory to avoid disk I/O.

 	b)







### OS Lecture-5(File System)

1)Contiguous Allocation--->File metadata stores:(start\_block, length)

  Problem of external fragmentation(Free space exists but not contiguous)

2)Linked List of Blocks--->File metadata stores first block only

  Each block stores pointer to next block.

  until we read the current block, the next address is unknown

3)FAT-->Linked list, but pointers stored in central table, not in

  blocks so disk blocks contain only data.

4)Inode-->Store all pointers of a file in Inode

  tells that to get content of this file go to inode then go to relevant blocks in inode

  Each Inode is 64 bytes which stores(type(directory/file),size,acces time,block pointers,etc) Block pointers contains file name \& inode number.

  Each inode keeps a link count that tells number of directory entries pointing to it.

5)Problems

 	1)Fragmentation->Defragmenter,Pre allocate some blocks,use	extents(instead of listing every block pointer in inode only store{start block, length}).

 	2)Locality->Cylinder groups,Block groups,

 		locality-aware file system()

 	3)Buffer Cache

6)Crash Consistency

  	#Order writes(write child first then parent to avoid dangling pointer) 

 	#Delete

 	    1)Truncate>first update inode size(remove pointer) 		    then clear data block bitmap(free blocks).

 	    2)Unlink>remove directory entry->decrement inode link 	    count-->if zero then free data block \& clear inode bitmap

 	#Move---->Causes circular dependency

 	#fsck-->after crash scan entire disk and rebuild consistency

           if inode exist but not referenced move it to lost+found

7)Write-Ahead Log

 	Log writes are sequential

 	During recovery read only commited log from head to tail in 	home location(Redo)->guarantees atomicity

logging(update tail pointer->write txn descriptor->write txn content->flush)->Commit(write txn commit->flush)->Checkpoint(write txn content to home locn->flush->update head->flush)

 

 	Buffer Conflicts,Log Size

