# Placement Preparation & Interview Experiences

This repository is a collection of the notes, coding practice, and interview experiences from my placement preparation, primarily for C++ development and systems-oriented roles.

I received a full-time offer as a **C++ Developer at QiCAP.ai** through campus placements. I also interviewed at Squarepoint Capital


## Table of contents

- [Interview experiences](#interview-experiences)
  - [QiCAP.ai](#qicapai)
  - [Squarepoint Capital](#squarepoint-capital)
- [Preparation](#preparation)
  - [Data Structures and Algorithms (DSA)](#data-structures-and-algorithms-dsa)
  - [C++](#c)
  - [CS fundamentals](#cs-fundamentals)
    - [Operating systems](#operating-systems)
    - [Concurrency and parallel programming](#concurrency-and-parallel-programming)
    - [Computer networks](#computer-networks)
    - [Computer architecture](#computer-architecture)
    - [Database management systems (DBMS)](#database-management-systems-dbms)
  - [Implementation practice](#implementation-practice)
  - [Projects and development workflow](#projects-and-development-workflow)
- [Resources](#resources)

## Interview experiences

The questions and approximate shortlisting numbers below are based on what I remember from the placement process.

| Company | Role(s) applied for | Process | Outcome |
| --- | --- | --- | --- |
| [QiCAP.ai](#qicapai) | C++ Developer | Online assessment, on-campus coding task and group discussions | Full-time offer |
| [Squarepoint Capital](#squarepoint-capital) | C++ Developer, Infrastructure | Online assessment, two buddy rounds for C++ | No further communication |

### QiCAP.ai

**Application route** — Campus placement

**Timeline** — Online assessment in October, group discussions on 15 November

QiCAP.ai was hiring for three roles (C++ Development, Quant Research, and Hardware). I applied only for the C++ role.

#### Round 1 — Online assessment

The assessment was conducted on HackerRank and consisted of **three DSA problems in 90 minutes**.

- Questions were drawn from a large pool, so candidates received different sets.
- The main topics were trees, graphs, Disjoint Set Union (DSU), and dynamic programming.
- I managed to solve all three questions. Solving around two seemed sufficient to make the shortlist.
- Approximately 25 candidates advanced to the group discussion stage.

#### Round 2 — On-campus assessment and group discussions

The team visited our campus for this round. It consisted of a coding assessment followed by two technical group discussions.

**Part 1 — Network packet parsing (60 minutes)**

We were given an implementation problem involving network packet parsing on HackerRank, with its built-in AI assistant enabled.

- The problem consisted of three equally weighted tasks, each building on the previous one. HackerRank provided test cases for the implementation.
- Task 1 involved parsing individual bytes, reconstructing the original packet, and checking whether it was corrupted.
- The subsequent tasks involved concepts related to firewalls, NAT, and proxies. I did not reach those tasks and do not recall their exact requirements.
- Given the time limit, the first task seemed to be the only realistically achievable one. As far as I recall, nobody fully completed a task.

**Part 2 — Networking group discussion (30 minutes)**

All candidates who attempted the coding assessment participated in a technical discussion on computer networks.

- IP, UDP, and Network Address Translation (NAT).
- Implementing TCP-style reliability on top of UDP.
- TCP reliability, flow control, and congestion control.
- Cumulative acknowledgements, selective acknowledgements (SACK), and retransmission.
- The practical design trade-offs involved in implementing these mechanisms.

The interviewers explored how these concepts work in real systems and the reasoning behind different design decisions.

**Part 3 — Operating systems and concurrency group discussion (30 minutes)**

Around 10 candidates were selected for this discussion based on their performance in the previous GD, the quality of their code, and how effectively they used the AI assistant (including their prompts).

- Inter-process communication (IPC) mechanisms.
- Mutexes, condition variables, lost wakeups, and spurious wakeups.
- Context switching, system calls, and cache affinity.
- Comparing memory-mapped I/O (`mmap`) with `read`.
- CPU scheduling policies, including writing C++-style pseudocode for a scheduler and discussing the trade-offs in each candidate's approach.

I was able to participate actively in both group discussions and explain the concepts in depth. The interviewers seemed to appreciate my reasoning and the discussion of trade-offs.

#### Outcome

Two days before 1 December, I received a call informing me that I had been selected for the full-time C++ Developer role. I was expecting another interview, as some other candidates had one, but QiCAP decided to extend a direct offer to me.

---

### Squarepoint Capital

**Application route** — Campus placement

**Timeline** — Online assessment in October, interviews in November

Squarepoint was hiring for four roles (C++ Development, Python Development, Infrastructure, and Desk Quant Analyst). I applied for C++ Development and Infrastructure.

#### Round 1 — Online assessment

The assessment was conducted on HackerRank, with different formats for the two roles.

| Role | Assessment |
| --- | --- |
| C++ Development | Two DSA problems in 60 minutes. One LeetCode medium-level mathematics problem and one LeetCode hard-level binary search problem. |
| Infrastructure | Seven MCQs on OS, concurrency, and networking, followed by three basic coding questions on scripting, REST APIs, and Docker. |

Around 20 candidates were shortlisted for the C++ buddy rounds, which began online in early November.

#### Round 2 — Buddy round 1 (approximately 40 minutes)

The interview started with a simple DSA problem. I had to implement the solution live in the HackerRank editor and run it against the test cases.

The remainder focused on computer science fundamentals.

| Area | Questions and discussion topics |
| --- | --- |
| C++ | Size of classes and empty classes, virtual functions, Rule of Five, RAII, the static keyword inside a class, and scoped enums |
| Memory and architecture | Structure padding, why alignment is necessary, false sharing, and segmentation |
| Networking | What happens when you enter `google.com` in a browser, DNS resolution, HTTP vs. HTTPS, and TCP vs. UDP |

#### Round 3 — Buddy round 2

Three candidates were shortlisted for this round in the C++ process.

**Live implementation**

I was asked to implement a sorted vector data structure supporting insertion, deletion, search, and erase operations.

The interviewer expected clean, modular C++ code using a class with appropriate constructors, a destructor, and assignment operators. The following were also part of the exercise.

- Explaining my implementation and the possible improvements to it.
- Writing custom test cases and checking the behavior of the data structure.
- Reasoning through follow-up questions and fixing bugs in the implementation.

I was able to work through the follow-ups and correct the bugs in my code during the interview.

**Systems and development questions**

- How `malloc` works internally, system calls, and context switching.
- Different concurrency primitives and when to use each of them.
- Git rebase vs. merge and Git pull vs. clone.
- How I maintained the codebase and collaborated with others during my internship.

#### Outcome

I did not receive any further communication after the second buddy round. As far as I know, one candidate went through another round and also did not hear back afterward.

---

## Preparation

My preparation focused on DSA, modern C++, and CS fundamentals. For quant dev roles, I found it particularly important to understand how the concepts interact.

### Data Structures and Algorithms (DSA)

DSA is an essential part of preparation for the SDE, Quant Developer, and Quant Researcher roles.

I initially followed Striver's DSA material and then moved on to good-quality medium and hard problems on LeetCode. Based on the assessments I encountered, I would prioritize these topics.

- **Graphs and trees** 
- **Dynamic programming**
- **Binary search** 
- **Priority queues** 

### C++

C++ is a major component of preparation for quant development roles. In addition to writing code, you should be comfortable explaining what happens during its execution, what memory it accesses, and what guarantees the language provides.

I recommend selecting relevant chapters from [LearnCpp](https://www.learncpp.com/) based on the topics you need to cover. An LLM can help explain lengthy sections or clarify doubts, especially when time is limited. Practice predicting the behavior of C++ snippets using [CppQuiz](https://cppquiz.org/) and check your reasoning against the language rules.

- [Object-oriented programming, constructors and destructors](C%2B%2B/OOPS.txt)
- [Inheritance](C%2B%2B/Inheritance.txt)
- [Virtual functions and polymorphism](C%2B%2B/VirtualFunctions.txt)
- [References and pointers](C%2B%2B/References_Pointers.txt)
- [Smart pointers and move semantics](C%2B%2B/SmartPointers_MoveSemantics.txt)
- [Memory](C%2B%2B/Memory.txt), [padding and alignment](C%2B%2B/Padding_Alignment.txt)
- [Scope, storage duration and linkage](C%2B%2B/Scope_Duration_Linkage.txt)
- [Const and constexpr](C%2B%2B/Const_Constexpr.txt)
- [Function overloading](C%2B%2B/Function_Overloading.txt), [function templates](C%2B%2B/Function_Templates.txt), [function pointers and lambdas](C%2B%2B/Function_Pointers.txt)
- [Vectors](C%2B%2B/Vectors.txt) and [strings](C%2B%2B/String.txt)
- [Enums](C%2B%2B/Enum.txt) and [switch statements](C%2B%2B/Switch_case.txt)
- [Files and preprocessing](C%2B%2B/Files.txt), [I/O](C%2B%2B/IO.txt)
- [Exception handling](C%2B%2B/Exceptions.txt)
- [C++17, C++20, C++23 and C++26 features](C%2B%2B/c%2B%2B_versions.txt)
- [C++ quizzes, type casting and miscellaneous concepts](C%2B%2B/Notes.txt)

[All C++ preparation notes](C%2B%2B/)

### CS fundamentals

Study each concept from the point of view of how it works inside an actual system. Interviewers can begin with a basic definition and quickly move into implementation details, hardware behavior, edge cases, and performance trade-offs.

#### Operating systems

**Recommended course material** — [Abhilash Jindal's COL331 slides](https://github.com/codenet/col331/tree/main/slides).

- **Processes and threads** — Understand process address spaces, process states, what threads share, and how per-thread state is maintained. Trace what happens during `fork`, a system call, an interrupt, and a context switch. Discuss the cost of switching tasks and the effect of cache affinity.
- **Virtual memory** — Understand paging, page tables, the TLB, demand paging, page faults, copy-on-write, and swapping. Trace how a virtual address is translated and what happens when its page is missing from physical memory.
- **Memory allocation** — Understand how a user-space allocator such as `malloc` manages blocks, obtains memory from the kernel through interfaces such as `sbrk` or `mmap`, reuses freed allocations, and deals with fragmentation.
- **System calls and file I/O** — Understand file descriptors, buffering, the page cache, and the path from a user-space I/O request to the kernel. Compare how `read` and `mmap` access file data and the trade-offs involving copying, page faults, and access patterns.
- **Scheduling and IPC** — Study round-robin, priority scheduling, starvation, and fairness. Compare pipes, shared memory, and message passing based on performance and synchronization requirements. Practice implementing a simple scheduler using queues.


#### Concurrency and parallel programming

**Recommended reading** — [*C++ Concurrency in Action*](https://beefnoodles.cc/assets/book/C++%20Concurrency%20in%20Action.pdf) by Anthony Williams.

Concurrency deserves particular attention for C++ systems roles. I encountered questions on it in both interview processes.

- **Synchronization primitives** — Know when to use a mutex, spinlock, semaphore, condition variable, or reader-writer lock. Compare blocking and busy waiting in terms of contention, critical-section length, and CPU utilization.
- **Condition variables** — Understand the relationship between the mutex, the shared predicate, and notification. Be able to explain lost wakeups, spurious wakeups, and why a waiting thread must recheck its predicate.
- **Correctness** — Study race conditions, data races, deadlocks, livelocks, and starvation. Practice tracing different interleavings of operations and testing concurrent behavior.
- **Atomics and memory ordering** — Understand atomic read-modify-write operations such as compare-and-swap, compiler and CPU reordering, acquire/release semantics, and sequential consistency.
- **Concurrent data structures** — Explore producer-consumer queues, thread pools, fine-grained and coarse-grained locking, and lock-free algorithms. Understand system-wide progress, individual thread progress, and the ABA problem when studying lock-free implementations.
- **Parallel performance** — Study workload partitioning, synchronization overhead, scalability, and how data locality and false sharing affect multithreaded programs.

**Notes and implementations**

- [Threads and synchronization](OS/Threads.txt)
- [Lock-free programming](OS/Lock_free.txt)
- [Producer-consumer queue](Adhoc%20codes/SPSPC_queue.cpp)
- [Reader-writer synchronization](Adhoc%20codes/reader_writer.cpp)
- [Lock-free queue](Adhoc%20codes/lock_free_queue.cpp) and [parallel sum](Adhoc%20codes/parallel_sum.cpp)

#### Computer networks

**Recommended course material** — Tarun Mangla's computer networks notes.

Focus heavily on the transport and network layers, particularly for C++ development roles where networking knowledge is frequently relevant.

- **Network layer** — IP addressing, routing, subnetting, NAT, fragmentation, and the roles of routers, firewalls, and proxies. Understand what changes in a packet as it travels through a network.
- **TCP and UDP** — Connection establishment and termination, sockets, ports, TCP byte streams, UDP datagrams, and the trade-offs between reliability and latency.
- **Reliable transport** — Sequence numbers, acknowledgements, retransmission timers, sliding windows, cumulative ACKs, SACK, Go-Back-N, and Selective Repeat. Try designing a reliable protocol over UDP that handles packet loss, reordering, and duplicates.
- **Flow control and congestion control** — Flow control protects the receiver from buffer overflow, while congestion control adjusts the sending rate to network conditions. Study receiver and congestion windows, slow start, congestion avoidance, and fast retransmit.
- **Application layer** — DNS resolution, HTTP, HTTPS, TLS, and the sequence of events that occurs when you enter a URL in a browser.
- **Network programming** — Packet and header parsing, byte order, checksums, buffer management, and verifying the length and integrity of incoming messages.

**Exercises and notes**

- [Transport layer](CN/Transport_Layer.txt)
- [Application layer](CN/Application%20Layer.txt)
- [IP parsing](Implementation/IP_parsing.cpp) and [TCP checksum](Implementation/TCP_checksum.cpp)

#### Computer architecture

Computer architecture connects the performance of a C++ program to the behavior of the processor and memory system.

- **Pipelining** — Understand instruction pipelines, stalls, structural hazards, data hazards, and control hazards. Study how forwarding and instruction scheduling help reduce stalls.
- **Branch prediction** — Understand how predictions keep the pipeline moving and why unpredictable branches can be expensive. Consider the effects on loops and performance-sensitive code.
- **Memory hierarchy** — Registers, L1/L2/L3 caches, main memory, cache lines, and temporal and spatial locality. Understand how sequential access, pointer chasing, and data layout affect cache behavior.
- **Cache organization** — Direct-mapped and set-associative caches, tags, sets, offsets, cache misses, and replacement policies.
- **Cache coherence** — Understand the MESI protocol, cache-line ownership, invalidation traffic, and false sharing. Consider how two threads writing to different variables on the same cache line can interfere with each other's performance.

**Notes** — [Computer architecture and cache coherence](Projects/architecture.txt), [padding and false sharing](C%2B%2B/Padding_Alignment.txt).

#### Database management systems (DBMS)

**Recommended course material** — Kaustubh Beedkar's DBMS notes.

DBMS is a relatively lower priority in preparation for C++ and quant development roles. Depending on the role, these are the fundamentals worth covering.

- **SQL** — Joins, aggregation, subqueries, and indexes.
- **Storage and indexing** — Buffer pools, page replacement, B+ trees, hash indexes, and the trade-offs between read performance and update overhead.
- **Query execution** — Sequential scans, index scans, nested-loop joins, hash joins, sort-merge joins, and basic query optimization.
- **Transactions and recovery** — ACID properties, isolation levels, concurrency anomalies, locking, write-ahead logging, and crash recovery.

**Notes** — [DBMS](DBMS/Notes.txt) and [SQL](DBMS/SQL.txt).

### Implementation practice

  It is useful to practice writing the underlying abstractions yourself. 

| Area | Practice implementations |
| --- | --- |
| Smart pointers | [Unique pointer](Adhoc%20codes/unique_ptr.cpp), [shared pointer](Adhoc%20codes/shared_ptr.cpp) |
| Containers | [Vector](Adhoc%20codes/vector.cpp), [string](Adhoc%20codes/String.cpp), [doubly linked list](Adhoc%20codes/DLL.cpp) |
| Synchronization | [Mutex](Adhoc%20codes/mutex.cpp), [reader-writer example](Adhoc%20codes/reader_writer.cpp), [producer-consumer queue](Adhoc%20codes/SPSPC_queue.cpp) |
| Low-level systems | [File descriptors](Implementation/file_descriptor.cpp), [IP parsing](Implementation/IP_parsing.cpp), [TCP checksum](Implementation/TCP_checksum.cpp), [floating-point addition](Implementation/floating_add.cpp) |

For each implementation, practice explaining ownership, invariants, time and space complexity, boundary cases, and possible optimizations. Write your own test cases and be prepared to debug the code live.

More code is available in the [ad hoc exercises](Adhoc%20codes/) and [implementation exercises](Implementation/) directories.

### Projects on CV

Be prepared to discuss the projects on your resume in depth, including your contribution, design decisions, bottlenecks, and how you collaborated with others. You should be able to defend every point in your resume

## Other Very Useful Resource

In my experience, **[GetCracked.io](https://getcracked.io/) is the Gold standard for quant development preparation**. It has interview questions from quant firms as well as practical CS implementation exercises. I found it especially helpful for understanding how code behaves in real systems. It also has dedicated tracks for trading and FPGA roles.
