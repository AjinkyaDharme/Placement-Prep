# Evidence and scope

This analysis is based on:

- The current Rust implementation under `database/`
- The local assignment specification in `Assignment_pdf.md`
- The query AST in `common/src/query.rs`
- The monitor, disk simulator, generated tests, and benchmark tooling in the repository

The public Notion URL returned only a Notion shell, so I could not independently verify whether it contains newer requirements than `Assignment_pdf.md`.

Important scope detail: the submission portal takes only `database/`. The supplied framework still provides `common`, `db_config`, `fd_wrapper`, monitor, and disk interfaces.

No benchmark improvements are claimed below because the repository does not contain controlled before/after measurements for the current implementation.

---

# 1. Assignment overview

## Problem

You built a memory-bounded relational query engine that processes block-encoded tables through a simulated disk interface.

The engine:

1. Receives a JSON query tree.
2. Receives a strict memory limit.
3. Reads table blocks through a disk protocol.
4. Executes relational operators.
5. Uses simulator-provided anonymous blocks for temporary storage.
6. Streams formatted result rows to a monitor.
7. Must match reference output exactly.

“Out-of-core” means the algorithm remains functional when the input and intermediate data exceed RAM. It keeps only a bounded working set in memory and spills state to external storage when necessary.

## Functional requirements

The assignment exposes five operators:

| Operator | Required behavior |
|---|---|
| `Scan` | Read every row from a table |
| `Filter` | Retain rows satisfying all predicates |
| `Project` | Select and optionally rename columns while preserving order |
| `Sort` | Sort by ordered ascending/descending keys |
| `Cross` | Produce the Cartesian product |

There is no aggregation operator in the AST. Do not claim that this implementation supports `GROUP BY`, aggregation, indexes, transactions, SQL parsing, or updates.

Input is a one-line JSON serialization of `Query`. Output is text:

```text
value1|value2|...|valueN|
```

terminated by:

```text
!
```

## Memory constraints

On Linux, the monitor applies:

- `RLIMIT_AS`: total virtual-address-space limit
- `RLIMIT_STACK`: stack limit
- Minimum configured memory in the supplied tests is commonly 64 MB
- The limit includes code, allocator metadata, stack, buffers, rows, hash tables, and sorting state

This matters because allocating a table-sized `Vec<Row>` can terminate the database even if the logical algorithm is correct.

## Disk/I/O constraints

- Database input tables are read-only.
- Direct temporary-file writes are forbidden by `RLIMIT_FSIZE = 0`.
- Scratch data must use anonymous blocks exposed by the disk simulator.
- A block is the smallest addressable unit.
- Files occupy contiguous ranges, but different files need not be adjacent.
- A row never crosses a block boundary.
- The final two bytes of a block store its row count.
- The simulator tracks reads, writes, blocks transferred, seeks, rotational latency, and transfer time.

## Performance requirements

Scoring includes:

- Simulated disk I/O time
- Database CPU execution time

Therefore, both of these matter:

```text
number of blocks transferred
number and pattern of disk commands
CPU allocations, parsing, comparisons, hashing, sorting, and copying
```

## Correctness requirements

The engine must preserve:

- Every qualifying row
- Duplicate rows and duplicate join matches
- Exact projection names/order
- Sort-key ordering
- Correct Cartesian-product multiplicity
- Correct textual formatting
- Correct output termination

For unordered queries, the monitor can sort result lines before comparison. For order-sensitive queries, it compares line by line.

---

# 2. Why this assignment exists

## Memory hierarchy

```text
CPU registers
    ↓
L1/L2/L3 cache
    ↓
RAM
    ↓
storage / simulated disk
```

RAM supports relatively low-latency random access. Storage has much higher access latency and transfers data efficiently in blocks.

Consequently:

- Reading one byte generally still incurs block-level work.
- Sequential reads amortize positioning and command overhead.
- Random reads cause more seek/rotational penalties in the simulator.
- Re-reading data may dominate the CPU cost of processing it.

## CPU-efficient does not imply I/O-efficient

Suppose two joins both perform roughly `O(N)` comparisons:

- Algorithm A reads each relation once.
- Algorithm B repeatedly rescans one relation.

They may have similar arithmetic complexity but radically different I/O costs.

Likewise, an `O(N log N)` external sort with sequential block accesses can outperform an ostensibly simpler nested-loop join that performs repeated random or full-table scans.

External-memory analysis therefore uses:

- `N`: data volume
- `M`: available memory
- `B`: block/page size

The fundamental unit is usually `N/B` block transfers, not individual tuple operations.

---

# 3. Actual architecture

## Process architecture

```text
Monitor
  ├─ sends JSON query and memory limit
  ├─ validates result rows
  │
  └── Database process
        ├─ reads query from FD 5
        ├─ writes result/commands to FD 6
        ├─ sends disk commands through FD 4
        └─ receives disk data through FD 3
              │
              └── Disk simulator
                    ├─ read-only table files
                    └─ writable anonymous scratch blocks
```

The database itself does not open table files with `File` or `OpenOptions`. It accesses them through `DiskClient` and Unix pipes.

## Data flow

```text
JSON QueryOp tree
    ↓
schema inference and plan optimization
    ↓
streaming table scan in block batches
    ↓
row-oriented Vec<Data> tuples
    ↓
filter/project/join pipeline
    ↓
optional hash-table materialization
or external-sort scratch runs
    ↓
optional merge
    ↓
formatted buffered output
```

## Execution model

This is best described as a callback-driven push pipeline, not a textbook pull-based Volcano iterator.

The core interface is effectively:

```rust
execute(operator, ..., output_callback)
```

A child produces an owned `Row`; the parent’s closure processes or forwards it.

Example:

```text
Scan reads row
  → invokes Filter closure
      → predicate passes
          → invokes Project closure
              → invokes output closure
```

It is:

- Pipelined for scans, filters, projections, hash-join probing, and output
- Materialized for hash-join build sides
- Materialized in bounded runs for external sort
- Partly materialized for merge joins
- Fully materialized for the chosen inner side of a raw `Cross`

It is tuple-at-a-time above block parsing, not vectorized execution.

---

# 4. Concrete execution example

Consider:

```sql
SELECT c_name, o_orderkey
FROM customer, orders
WHERE c_custkey = o_custkey
  AND o_orderstatus = 'F'
ORDER BY o_orderkey;
```

Conceptual AST:

```text
Project
  Sort(o_orderkey)
    Filter(c_custkey = o_custkey, o_orderstatus = 'F')
      Cross
        Scan(customer)
        Scan(orders)
```

Execution:

1. `optimize_query_plan` determines required columns.
2. `o_orderstatus = 'F'` is pushed into the `orders` operand.
3. Unneeded customer/order columns are projected away early.
4. The optimizer estimates operand cardinalities using statistics.
5. The join executor detects cross-side equality.
6. It chooses the estimated smaller input as the hash-build side.
7. The build side is scanned once and inserted into a hash table.
8. The probe side is scanned; only filtered order rows reach the hash probe.
9. Matching customer/order rows are concatenated.
10. Sort buffers rows until its memory budget is reached.
11. If the buffer fits, it sorts in memory.
12. Otherwise it writes sorted runs to anonymous blocks and k-way merges them.
13. Projection retains the two output columns.
14. `main.rs` formats rows into a reusable `String` and writes them through a buffered monitor stream.

### What happens in RAM?

- Scan byte buffer
- Parsed rows temporarily
- Hash table for one join side
- Sort buffer up to its budget
- Merge cursor buffers
- Output buffer

### What happens on disk?

- Customer/order table blocks are read.
- Sorted runs are written/read only if sorting spills.
- No ordinary host temporary file is created.

### What does the CPU do?

- Decode fields
- Evaluate predicates
- Hash keys
- Clone/concatenate matching values
- Compare sort keys
- Serialize spilled rows
- Format final values

### What does Rust do?

- Owns each produced `Row`
- Borrows schemas and configuration
- Moves rows through callbacks
- Drops temporary vectors/strings through RAII
- Enforces ordinary aliasing except where explicitly bypassed with `unsafe`

---

# 5. Module-by-module code explanation

## `main.rs`

Responsibilities:

- Parse `--config`
- Load `DbContext`
- Establish the four fixed-descriptor channels
- Parse query JSON
- Request memory limit
- Optimize and execute query
- Format and stream result rows

Ownership:

- `DbContext`, `DiskClient`, `ExecCtx`, query, and output buffers are owned by `db_main`.
- `execute` borrows context and mutable execution/disk state.
- Rows are passed by value into the output closure.

Allocations:

- Query JSON deserialization allocates the AST and strings.
- `line_buf` is allocated once with capacity and reused.
- Numeric formatting uses stack-local `itoa`/`ryu` buffers.
- Strings are appended into `line_buf`.

I/O:

- `BufWriter` batches output to the monitor.
- It must flush after protocol commands and final output.

## `io_setup.rs`

Creates wrappers around fixed FDs:

- Disk input: 3
- Disk output: 4
- Monitor input: 5
- Monitor output: 6

The returned `impl Read`/`impl Write` hides the concrete wrapper while retaining static dispatch at the call site.

## `disk_client.rs`

`DiskClient<R, W>` owns:

- `BufReader<R>`
- `BufWriter<W>`
- Block size
- Anonymous-region starting block
- File-location metadata caches

Methods:

- Query block size and anonymous start
- Cache table start block and number of blocks
- Read contiguous block ranges into a reusable `Vec<u8>`
- Write aligned block ranges to anonymous storage

Important behavior:

```rust
buf.clear();
buf.reserve(...);
unsafe { buf.set_len(total); }
reader.read_exact(buf)?;
```

The unsafe length increase avoids zero-initializing a large buffer before `read_exact` overwrites it.

Invariant:

- Every byte must be initialized by successful `read_exact` before it is observed.
- On an I/O error, callers must not use partially initialized bytes.

This is performance-motivated but requires careful auditing.

## `row.rs`

### `Row`

```rust
type Row = Vec<Data>;
```

Each tuple owns its values.

Implications:

- Numeric values are stored inline in `Data`.
- Each string owns a heap-allocated `String`.
- A row owns a separate `Vec<Data>` allocation.
- Join/project operations may clone `Data`, causing string allocations and copies.

### `Schema`

Owns:

- Ordered column names
- Ordered types
- `HashMap<String, usize>` for name lookup

The index improves planning-time and setup-time column resolution.

It is not normally consulted for every predicate evaluation: predicates are resolved to integer indexes first.

### Serialization

- Numeric fields use little-endian representation.
- Strings use bytes followed by `0`.
- Rows are packed without padding.
- `row_serialized_size` computes encoded size before writing.
- `deserialize_block` reconstructs owned rows.

### Comparison

- Same-type integers use total ordering.
- Floats use partial comparison.
- Mixed numeric types are converted to `f64`.

Weakness: converting `i64` to `f64` can lose precision above `2^53`. Correctness therefore depends on actual data ranges or same-type comparisons.

## `scan.rs`

The scan reads up to 1024 contiguous blocks per disk command.

Variants include:

- Full scan
- Projected scan
- Filtered scan
- Filtered projected scan

Projection pruning on row storage does not reduce base-table blocks read, because all columns are packed into each row. It does reduce:

- Decoding work
- String allocations
- Row width
- Hash-table memory
- Sort-run size
- Intermediate I/O

Filter fusion evaluates constant predicates while decoding. When a predicate fails, `skip_remaining_cols` advances over the rest of that encoded row without constructing its remaining `Data` values.

This is early materialization avoidance, not an index scan: every source block is still read.

Unsafe fixed-width reads use `read_unaligned`. The caller relies on valid block formatting and sufficient bytes.

## `executor.rs`

### `ExecCtx`

Tracks:

- Sort-memory budget: 22% of configured limit
- Hash-memory budget: 30%
- Next anonymous sort block
- Merge-join scratch regions
- Reusable merge scratch starts

The remainder of the process limit is headroom for:

- Executable/runtime
- stack
- scan buffers
- output buffers
- schemas/AST
- cursor buffers
- row and hash-map overhead
- allocator fragmentation

This budgeting is heuristic rather than a formal memory guarantee.

### Schema inference

`schema_of` recursively computes output schemas without reading data.

It allocates new column/type vectors and hash indexes. This is planning overhead, not per-row overhead.

### Optimizer

Actual optimizations:

- Required-column propagation
- Projection pruning
- Local predicate pushdown
- Multi-relation cross flattening
- Statistics-based row estimation
- Greedy left-deep join ordering
- Intermediate projection pruning
- Limited sort elimination

The join optimizer is greedy, not exhaustive dynamic programming.

It chooses:

1. A small estimated starting participant.
2. A connected next relation minimizing estimated join output.
3. A left-deep plan.

Trade-off: planning is inexpensive, but estimates can be wrong and it may miss the global optimum.

### Cardinality estimation

Uses available:

- Cardinality
- Density
- Range
- Histogram
- Physical-order flags

Statistics are approximate, so they should influence performance decisions only.

Critical concern: multi-key sort elimination treats density `>= 0.95` as effectively unique. That is not a correctness-safe proof of uniqueness. If the first key has duplicates, later sort keys still matter. Approximate statistics should not be used to remove a logically required sort. This optimization should be made conservative before defending “strict correctness.”

### Hash join

Triggered by:

```text
Filter
  Cross(left, right)
```

with at least one cross-side equality predicate.

The executor:

1. Resolves join-key positions.
2. Estimates both sides.
3. Chooses the smaller estimated side as build.
4. Builds an in-memory hash table.
5. Streams the other side as probe.
6. Evaluates residual predicates.
7. Emits concatenated rows.

`RowBucket` stores one row without a nested vector and promotes to `Many(Vec<Row>)` when duplicate keys occur.

Numeric single-column keys use canonical `u64` bits. Other keys are encoded into `Vec<u8>`.

A custom `FxHasher` reduces hash CPU cost. Hash-map collision correctness remains intact because `HashMap` checks key equality.

Memory behavior:

- Every build row is owned by the table.
- Duplicate keys retain every row.
- Generic keys allocate owned byte vectors for distinct entries.
- The implementation estimates observed memory and aborts the build at its budget.

If the limit is reached, it clears the hash table and re-executes the join as sort-merge. That preserves boundedness better than continuing, but the partially completed build scan becomes wasted I/O and CPU.

This is not Grace hash join: there is no hash partitioning of both inputs to disk.

### Sort-merge fallback

When a hash build is predicted or observed to exceed memory:

1. Construct sort operators for both sides.
2. Sort each side on join keys.
3. Materialize the sorted build side into anonymous blocks.
4. Stream the sorted probe side.
5. Advance a build-run cursor.
6. Buffer the current equal-key build group.
7. Emit the cross product of equal-key groups.

Weakness: one highly duplicated build key can make `build_group: Vec<Row>` very large. That group is not explicitly bounded by the memory budget.

### Raw `Cross`

Without an equality join pattern, `exec_cross`:

1. Estimates both children.
2. Fully materializes the smaller side into `Vec<Row>`.
3. Streams the outer side.
4. Concatenates every pair.

This is a memory-risk path: it has no spill mechanism or explicit memory guard. For a large non-equi Cartesian product, it is not robustly out-of-core.

### Filter

Predicates are resolved once to positional indexes.

Constant predicates on direct scans can be fused into block parsing.

For a cross:

- Single-side predicates are pushed into children.
- Equality predicates may become hash/merge join keys.
- Residual predicates run after key matching.

### Project

Direct scan projections invoke projected decoding.

General projection constructs a new `Vec<Data>` and clones selected values. Numeric clones are cheap; string clones allocate and copy.

### Sort

- Buffers owned rows.
- Estimates in-memory footprint.
- Uses `sort_unstable_by`.
- Spills sorted runs when budget is reached.
- Uses bounded fan-in 128 for multipass merging.
- Streams final merge output.

Unstable sort is valid because equal sort-key rows have no required relative order unless additional tie-breakers are present.

## `external_sort.rs`

### `SortedRun`

Metadata only:

```text
start block
number of blocks
```

### `spill_run`

Serializes sorted rows into batches of 256 blocks and writes sequentially to anonymous storage.

### `RunCursor`

Maintains:

- Run extent
- Next block index
- Raw byte buffer
- Parsed row buffer
- Current row index

It prefetches 16 blocks per refill.

### K-way merge

- One cursor per run
- One current row per run in a `BinaryHeap`
- Pop smallest row
- Refill from that cursor
- Repeat

CPU complexity is approximately `O(R log k)` for `R` rows and `k` concurrent runs.

---

# 6. Rust ownership and allocation model

## Who owns a row?

The operator that currently holds the `Row` owns it. Passing it into a callback moves ownership unless it is borrowed.

Examples:

- Scan creates and owns a row, then moves it to its callback.
- Filter either drops the row or moves it onward.
- Hash build moves it into `HashTable`.
- Sort moves it into `buf`.
- Output borrows values while formatting, then drops the row.

## `Vec<Data>`

Advantages:

- Contiguous `Data` array
- Cheap indexed access after predicate resolution
- Easy movement between operators

Costs:

- One heap allocation per row
- `Data` is larger than the largest enum payload
- Strings add separate heap allocations
- Rows are not compact, fixed-width records in memory
- Pointer chasing occurs for strings and nested vectors

## `String`

Decoded strings are owned. `decode_string_field` allocates.

Projected scans avoid allocating unneeded string columns. Filtered projected scans can also avoid decoding strings that are neither selected nor predicates.

## `Box<QueryOp>`

The AST uses boxes because recursive enums otherwise have infinite size.

A `Box`:

- Allocates one node on the heap
- Provides stable ownership
- Makes recursive planning straightforward
- Adds pointer chasing during planning

Query planning cost is normally tiny relative to large scans.

## References and lifetimes

Examples:

- `HashJoinPlan<'a>` borrows child operators and predicates from the optimized plan.
- `schema_of` borrows `QueryOp` and `DbContext`.
- Predicate evaluators borrow rows and constants.
- `Out<'a>` is a borrowed trait-object callback.

Borrowing avoids copying configuration, plans, and rows merely to inspect them.

## Closures

Closures implement operator pipelines.

Benefits:

- Rows can be forwarded without constructing a relation object.
- State such as hash maps, buffers, or output writers can be captured.

Cost:

- `Out` uses dynamic dispatch through `dyn FnMut`.
- Scan callbacks are generic and can be monomorphized.
- Deep operator trees create nested callback calls.

## `Clone`

Important clone sites include:

- Plan copying and rewrites
- Schema names/types
- Projection values
- Join-row concatenation
- Merge-join keys and duplicate groups
- Generic hash keys

Expensive cases are mainly owned `String` values.

A more allocation-efficient engine would use compact row buffers, string references into immutable blocks, dictionary encoding, or late materialization. Those are not implemented.

## `Vec::with_capacity` and `reserve`

Used to reduce reallocations for:

- Rows
- Serialization buffers
- Output lines
- Hash maps
- Intermediate key buffers

`reserve` may reallocate and move the vector’s backing storage. Existing references into it would become invalid; the code generally does not retain such references across reserve operations.

## RAII

When a vector, hash map, run cursor, or string leaves scope:

- Rust calls `Drop`.
- Heap allocations are released.
- No manual `free` is required.

Anonymous simulator blocks do not have file cleanup semantics. The process exits after one query, and simulator state disappears with its process.

---

# 7. Actual memory behavior

## Persistent in-process state

- Query AST
- Database configuration
- schemas
- disk metadata caches
- execution context

## Bounded working buffers

- Scan raw buffer: up to `1024 × block_size`
- Disk `BufReader`/`BufWriter`: 512 KiB each
- Monitor output buffer: 256 KiB
- External-sort row buffer: nominally 22% of memory limit
- Hash build: nominally 30%
- Cursor prefetch: 16 blocks per active cursor

At a typical 4096-byte block size, one scan batch is approximately 4 MiB. That is an inference from configured block size, not a universal constant.

## Potentially unbounded or weakly bounded state

- Raw `Cross` inner relation
- Merge-join duplicate build group
- Number/size of output rows, although output is streamed
- Allocation overhead not captured exactly by row estimates
- Nested execution buffers when operators compose

## Peak vs working-set memory

- Peak memory: maximum process footprint at any instant.
- Working set: memory actively touched during a phase.
- Temporary memory: sort rows, hash tables, cursor buffers, serialization buffers.
- Persistent disk storage: source tables and anonymous scratch runs.

## 100 GB input, 512 MB RAM

### Scan/filter/project

Works in bounded batches:

1. Read a block batch.
2. Parse rows.
3. Filter/project.
4. Stream output.
5. Reuse buffers.

Input size affects duration, not proportional RAM.

### Sort

1. Fill the sort-memory budget.
2. Sort that batch.
3. Spill a run.
4. Repeat over 100 GB.
5. Merge runs, possibly in several passes.

RAM remains broadly bounded. Temporary scratch approaches the data volume being sorted per generation/pass.

### Hash join

If the selected build side fits, it remains in memory.

If not:

- Prediction may select sort-merge directly.
- Runtime guard may abandon hash build and re-execute as sort-merge.

### Failure-prone cases

A 100 GB raw Cartesian product or a massive duplicate merge key can exceed memory because those paths are not fully externally partitioned.

---

# 8. Disk I/O model

Let:

- `P = ceil(N/B)` input pages
- `M_p = floor(M/B)` usable memory pages
- `k` = merge fan-in
- `r` = initial number of runs

## Streaming scan

```text
Read: P pages
Write: 0 scratch pages
Passes: 1
```

Projection pruning does not reduce `P` for row storage, but can reduce later intermediate pages.

## In-memory hash join

For relation page counts `P_R` and `P_S`:

```text
Read: P_R + P_S
Scratch writes: 0
Scratch reads: 0
Passes: one per side
```

Output is sent through a pipe, not written to simulated disk.

## External sort

Initial run generation:

```text
Read P
Write P
```

Each intermediate merge pass:

```text
Read P
Write P
```

Final streaming merge:

```text
Read P
```

Approximate total:

```text
2P × initial/intermediate materializing stages + P final read
```

A conventional expression is approximately:

```text
O((N/B) × log_(M/B)(N/B))
```

block I/Os, subject here to fixed fan-in 128 and actual row expansion/packing.

## Sort-merge join

Costs include:

- Reading both original inputs
- Sorting one or both sides
- Writing and reading sort runs
- Additional write/read of the build-side merge run
- Output streaming

Exact page count depends on whether each side fits in memory and how many merge passes are needed.

## Hash-build failure

If runtime memory detection fails after scanning part of the build side:

```text
partial build scan
+ clear hash table
+ reread during sort-merge execution
```

That is correct but I/O-expensive.

## Access patterns

Good:

- Base scans read contiguous blocks.
- Run spills write contiguous ranges.
- Individual run cursors read sequentially.
- Batch sizes reduce protocol round trips.

Less ideal:

- K-way merge interleaves reads among runs.
- Separate source files and distant scratch ranges can cause simulator seeks.
- Sparse merge regions are far apart by design.
- Scratch-range non-overlap is assumed rather than formally allocated.

---

# 9. File-I/O facts

The database uses:

- `Read`
- `Write`
- `BufReader`
- `BufWriter`
- `read_exact`
- `write_all`
- `flush`

It does not use for table execution:

- `File`
- `OpenOptions`
- `Seek`
- `SeekFrom`
- memory mapping
- direct I/O
- asynchronous I/O

Those concepts may be useful in another engine, but claiming this implementation uses them would be wrong.

Buffered I/O helps reduce host-level system calls, but each disk protocol command still requires a flush before waiting for a response.

---

# 10. External algorithms and joins

## Nested-loop / Cartesian path

Actual implementation:

- Fully materialize estimated smaller side.
- Stream larger side.
- Pair each outer row with every inner row.

CPU:

```text
O(|R| × |S|)
```

Memory:

```text
O(min(|R|, |S|) rows)
```

Disk:

```text
one scan of each input
```

provided inner materialization fits.

It is not block nested-loop join and has no spill support.

## Hash join

Average CPU:

```text
O(|R| + |S| + output)
```

Worst-case CPU can degrade due to pathological hashing or enormous duplicate buckets.

Memory:

```text
O(build rows + distinct keys)
```

Disk:

```text
one read pass per input
```

when build fits.

Under skew:

- Large duplicate buckets consume memory.
- Probe rows can produce large output multiplicity.
- `RowBucket::Many` grows dynamically.

## Sort-merge join

CPU:

```text
O(R log R + S log S + output)
```

Memory:

- Bounded sort buffers
- Merge cursors
- Potentially unbounded equal-key build group

Disk:

- External-sort passes
- Build-run materialization
- Sequential merge reads

## Grace hash join

Not implemented.

A Grace hash join would:

1. Partition both sides by hash to disk.
2. Process matching partition pairs.
3. Recursively repartition oversized/skewed partitions.

It could avoid sorting when neither side fits, but adds partition writes, reads, skew handling, and more complex scratch management.

---

# 11. Sorting

## Why ordinary sorting is insufficient

`Vec<Row>::sort_unstable_by` requires every row to be resident simultaneously. That fails when relation size exceeds RAM.

## Actual external-sort phases

### Run generation

```text
stream input
→ append rows until budget
→ sort_unstable_by
→ serialize sequentially to scratch blocks
→ clear/reuse buffer
```

### Merge

```text
one RunCursor per active run
→ one candidate row in BinaryHeap per cursor
→ pop minimum
→ emit/write it
→ refill from same cursor
```

### Fan-in

At most 128 runs are merged together. More runs cause additional merge passes.

Trade-off:

- Higher fan-in reduces passes.
- Higher fan-in increases cursor/raw-row memory and interleaving.
- Lower fan-in saves memory but increases I/O passes.

## Rust sort cost

`sort_unstable_by` avoids stable-sort requirements and extra stability guarantees, but comparisons still:

- Index through `Vec<Data>`
- Pattern-match `Data`
- Dereference strings
- Potentially compare several keys

For wide rows or expensive strings, row movement and comparator cost may be substantial.

---

# 12. Optimizations actually present

| Optimization | Naive approach | Current implementation | Benefit | Trade-off |
|---|---|---|---|---|
| Block batching | Read one block per command | Up to 1024 blocks | Fewer commands, sequential transfer | ~4 MiB buffer at 4 KiB blocks |
| Buffer reuse | Allocate byte vector each read | Reuse `Vec<u8>` | Fewer allocations/zero-fills | Unsafe initialization |
| Buffered pipes | Tiny writes | `BufReader`/`BufWriter` | Fewer syscalls | Must flush protocol boundaries |
| Projection pushdown | Decode/store all columns | Decode only required columns | CPU/RAM/intermediate I/O | Base row-store pages unchanged |
| Filter fusion | Build every row then filter | Filter during decoding | Fewer objects/allocations | More specialized scan code |
| Predicate pushdown | Filter after joins | Push single-side conditions | Smaller joins | Plan rewriting complexity |
| Join reordering | Preserve AST cross order | Greedy stats-based left-deep tree | Smaller intermediates | Estimate sensitivity |
| Hash join | Cartesian then filter | Build/probe equality join | Avoids `R×S` comparisons | Build must fit |
| Numeric hash key | Allocate generic key bytes | Canonical `u64` key | Less allocation/hashing | Cross-type numeric precision concern |
| Single/Many bucket | Always `Vec<Row>` per key | Inline first row | Fewer tiny vectors | More enum branching |
| Hash preallocation | Grow repeatedly | Estimate and reserve | Fewer rehashes | Bad estimates waste memory |
| External sort | Load all rows | Sorted runs + k-way merge | Out-of-core operation | Scratch I/O |
| Bounded fan-in | Cursor for every run | Max 128 | Controls memory | More merge passes |
| Cursor prefetch | One block | 16 blocks | Fewer read commands | More memory per cursor |
| Batched spill | One block/write | 256 blocks | Fewer commands | 1 MiB batch at 4 KiB blocks |
| Sort elimination | Always sort | Skip physical single-key order | Avoids all sort work | Multi-key density optimization is unsafe |
| Resolved predicates | Lookup columns per row | Resolve to indexes once | Hot-path CPU reduction | Setup allocation |
| Fast formatting | `format!` allocations | `itoa`/`ryu` stack buffers | Less allocation | Must match reference formatting |
| Unstable sort | Stable sort | `sort_unstable_by` | Lower overhead | No stable equal-key order |
| Reusable output string | Allocate per row | Clear/reuse capacity | Fewer allocations | Retains peak capacity |

---

# 13. Why it is faster than a naive engine

## Naive

```text
read entire table
→ deserialize every column
→ materialize every operator result
→ compute Cartesian products
→ filter afterward
→ sort everything in RAM
→ write one small piece at a time
```

## Current

```text
read contiguous block batches
→ decode only needed columns
→ reject rows early
→ pipeline unary operators
→ use hash join for equality
→ bound sort memory and spill runs
→ merge sequentially
→ buffer output
```

### Likely dominant factor

For large relations and spilling workloads, simulated block I/O is likely dominant.

For selective scans and in-memory joins, CPU costs can dominate:

- Heap allocation per row/string
- Deserialization
- hashing
- cloning joined/projected strings
- comparator work

Only profiling can establish the dominant factor for a specific query.

---

# 14. Cache and CPU analysis

## Cache-friendly aspects

- Raw disk blocks are contiguous.
- `Vec<Data>` stores values contiguously within a row.
- Scan parsing is sequential.
- Numeric hash keys are compact.
- Buffers are reused.
- Projection reduces downstream row width.
- Batched writes reduce control-path overhead.

## Cache-unfriendly aspects

- Each row is a separate allocation.
- Every string is another allocation.
- Hash maps involve irregular memory access.
- `RowBucket::Many(Vec<Row>)` adds indirection.
- AST uses boxed nodes.
- Join concatenation clones values into fresh vectors.
- K-way heaps and multiple cursors jump among runs.
- `Data` enum layout wastes space relative to compact typed columns.

This is a row-oriented, owned-value design, not a cache-optimal vectorized/columnar engine.

---

# 15. Rust performance facts relevant here

## `Vec<T>`

- Owns contiguous capacity.
- `push` is amortized `O(1)`.
- Growing past capacity reallocates and moves elements.
- `with_capacity` avoids early reallocations.
- `reserve` may allocate and move storage.
- `clear` drops elements but retains capacity.

## Iteration

- `iter()` borrows elements.
- `iter_mut()` mutably borrows them.
- `into_iter()` consumes the collection and yields owned values.
- Optimized Rust iterators are frequently inlined and compile to loops, but this must be verified by profiling/assembly, not assumed.

## `clone()`

For this code:

- Numeric `Data` clone: small value copy.
- String `Data` clone: heap allocation and byte copy.
- `Row` clone: new vector plus per-value clones.
- Query-plan clone: recursive allocations and string clones.

## Generics and dispatch

- `DiskClient<R, W>` and generic scan callbacks are monomorphized.
- `Out = &mut dyn FnMut(...)` introduces dynamic dispatch.
- This is a deliberate ergonomics/pipeline trade-off.

## Bounds checks

Indexing rows by resolved positions may perform bounds checks. LLVM can eliminate some but not necessarily all.

Unsafe scan reads reduce some parsing overhead but shift safety responsibility to block-format invariants.

---

# 16. Concurrency

The assignment is explicitly single-threaded. `RLIMIT_NPROC = 1` prohibits creating additional processes/threads in the intended Linux environment.

## Where parallelism could help without that restriction

- Parallel scan ranges
- Parallel predicate evaluation
- Parallel hash partitioning/build
- Parallel independent hash partitions
- Parallel sort-run generation
- Parallel run merges
- Pipeline parallelism between operators

## Where it can hurt

- Multiple readers can turn sequential I/O into competing random I/O.
- Shared hash tables cause locking/contention.
- Per-thread buffers multiply memory.
- Atomic counters and work queues add synchronization.
- Adjacent per-thread counters can false-share cache lines.
- Memory bandwidth may saturate before CPU cores.
- Output ordering requires coordination.

For a single physical disk, blindly parallelizing reads can worsen throughput. For cached data or NVMe, parallel CPU work may help more.

---

# 17. Complexity summary

| Operation | CPU | RAM | Simulator I/O |
|---|---:|---:|---:|
| Scan | `O(N)` fields | block batch + rows in current block | `P` reads |
| Filter | `O(N·q)` predicates | streaming | inherited child I/O |
| Project | `O(N·c)` selected values | one output row at a time | inherited; may shrink later scratch |
| Raw Cross | `O(RS)` | smaller relation | one pass per child if fit |
| Hash join | avg. `O(R+S+out)` | build side | `P_R+P_S` |
| External sort | `O(N log N)` comparisons | sort budget + cursors | external merge complexity |
| Sort-merge join | sorting + `O(R+S+out)` merge | buffers + duplicate group | both sorts + build-run I/O |
| Output | `O(output bytes)` | reusable line buffer | pipe, not simulator storage |

---

# 18. Edge cases

## Empty relation/output

- Scans emit no rows.
- Empty hash build yields no matches.
- Empty sort buffer emits nothing.
- Output still ends with `!`.

## One row

Typically stays in memory and avoids spill.

## Duplicate join keys

`RowBucket::Many` retains every build row. Probe produces every matching pair.

## Large duplicate merge key

Correct multiplicity is attempted, but the whole build key group is buffered and can exceed RAM.

## Oversized row

Scratch writers assert that a serialized row plus two-byte count fits in one block. A row larger than one block causes panic rather than graceful recovery.

## Final partial block

Writers seal it with its row count and write only complete block-sized storage.

## Corrupt data

Parsing uses indexing, assertions, and `unwrap`; malformed blocks can panic. The assignment assumes valid generated input.

## EOF / short read

`read_exact` returns an error. Errors propagate through `anyhow::Result`.

## NaN

Float partial comparison can return `None`. Sort fallback behavior is not a formally specified SQL total-order implementation.

## Scratch exhaustion/overlap

There is no formal free-list allocator for all scratch runs. Sort scratch grows monotonically, while merge ranges use sparse offsets and reuse. Overlap avoidance is assumed rather than proven for arbitrary enormous workloads.

---

# 19. Correctness and testing

## Correctness mechanisms

- Typed schema-based decoding
- Predicates resolved to exact column positions
- Conjunctive predicate evaluation
- Hash buckets retain duplicates
- Residual predicates evaluated after key matching
- Sort comparators process keys in order
- Explicit row-count metadata for scratch blocks
- Monitor validates every output row

## Test corpus

The generator contains:

- 50 correctness-oriented queries
- 10 larger benchmark queries

Coverage includes:

- Scans
- Projections
- Constant filters
- Multi-predicate filters
- Sorting
- Two-way and multiway joins
- Self-join aliases
- Duplicate-sensitive output
- Ordered and unordered validation

## Weaknesses

- No strong unit/property tests are apparent for internal parser, serializer, optimizer, hash collisions, spill boundaries, or memory thresholds.
- Statistics are approximate, but one sort-elimination rule uses them for a correctness decision.
- No adversarial tests are shown for:
  - extreme skew
  - rows near block size
  - huge duplicate groups
  - integer values above `2^53`
  - NaN
  - scratch-region overlap
  - forced hash-build failure midway

---

# 20. What I would improve

## A. Remove unsafe multi-key sort elimination

Current:

```text
physical first-key order + density >= 0.95
→ remove full multi-key sort
```

Problem: 95% distinct still permits duplicates; later keys determine required order.

Change:

- Eliminate only a proven single-key ascending sort.
- Or represent exact unique-key/compound-order metadata separately.

Benefit: restores strict correctness.

## B. Implement Grace hash join

Current:

```text
hash build too large → sort both sides
```

Change:

```text
partition both sides by hash
→ process matching partitions
→ recursively repartition oversized partitions
```

Benefit: can reduce comparison/sort CPU.

Trade-off: partition I/O, skew handling, scratch allocation complexity.

## C. Replace raw Cross materialization

Current:

- Materializes smaller child without a memory guard.

Change:

- Block nested-loop join for true Cartesian/non-equi cases.
- Spill inner blocks and iterate bounded chunks.

Benefit: guaranteed bounded RAM.

Trade-off: repeated scans or scratch I/O.

## D. Bound duplicate groups in merge join

Current:

- Entire equal-key build group in memory.

Change:

- Spill oversized groups.
- Or buffer the smaller equal-key group and replay the other group from scratch.

Benefit: handles extreme skew.

## E. Compact/vectorized representation

Current:

```text
Vec<Row>
Row = Vec<Data>
String = owned allocation
```

Change:

- Column vectors or compact typed row batches
- Offset/length string representation
- Batch-at-a-time predicates and projection

Benefit:

- Better cache locality
- Fewer allocations
- Potential SIMD
- Lower enum overhead

Trade-off: much larger refactor and more complex lifetimes.

## F. Avoid string clones in joins/projections

Possible designs:

- Arena-backed strings
- Shared immutable string storage
- Dictionary encoding
- Row references plus late materialization

Benefit: less allocation/copying.

Trade-off: ownership complexity and block-lifetime management.

## G. Formal scratch allocator

Track allocated extents and reuse completed runs safely.

Benefit: prevents overlap and controls temporary-space growth.

## H. Better memory accounting

Current estimates omit some allocator/hash-map overhead.

Change:

- Phase-specific central memory manager
- Account raw buffers, cursor buffers, map capacity, rows, strings, heap metadata
- Adapt fan-in to actual available bytes

## I. Better statistics and join search

- Distinct-value estimates per projected alias
- Histogram overlap for joins
- Dynamic programming for small join graphs
- Cost model including spills and page widths

## J. Profile before micro-optimizing

Use:

- `perf`
- Callgrind
- heap profiling
- simulator metrics
- controlled query workloads

Do not assume hashing or formatting dominates without evidence.

---

# 21. Quant interview positioning

This project credibly demonstrates:

- External-memory algorithm implementation
- Memory-bounded execution
- Block I/O reasoning
- Query-plan rewrites
- Join algorithm selection
- External merge sort
- Rust ownership and resource management
- Performance/correctness trade-offs
- Working under OS-enforced constraints

Do not exaggerate it as:

- A production SQL database
- A transactional database
- A concurrent query engine
- A distributed system
- A columnar/vectorized engine
- A system with indexes or a buffer-pool replacement policy

A strong presentation acknowledges both the design and its boundaries.

---

# 22. Interview question bank

## Level 1: What did you build?

**Ideal answer:**  
A single-threaded Rust query executor that consumes a JSON relational plan, reads block-encoded tables through a disk simulator, executes scan/filter/project/sort/cross, recognizes equality joins, and remains bounded for large sorts by spilling runs to anonymous blocks.

**Concept tested:** Clear project ownership.

**Wrong answer:** “I built a database in Rust.”

**Follow-up:** Is it a SQL database?

**Strong follow-up:** No. SQL is converted externally into a fixed AST. The engine does not implement parsing, transactions, indexes, updates, or aggregation.

---

## Level 2: Why is it out-of-core?

**Ideal answer:**  
Because source tables or sort intermediates can exceed RAM. Scans retain only block batches, while sorting creates bounded in-memory runs and spills them to simulator scratch blocks.

**Concept tested:** Working-set reasoning.

**Wrong answer:** “Because disk is slower than RAM.”

**Follow-up:** Is every operator out-of-core?

**Strong follow-up:** No. External sort is bounded, and oversized hash joins fall back to sort-merge. But raw Cross materialization and merge duplicate groups are weaknesses.

---

## Level 2: What execution model is used?

**Ideal answer:**  
A push-based callback pipeline. `execute` receives a callback; children move owned rows into parent closures. It resembles Volcano semantically but is not a pull-based `next()` iterator.

**Concept tested:** Ability to describe actual code rather than repeat textbook terminology.

**Wrong answer:** “It uses Volcano because all databases do.”

**Follow-up:** Where does pipelining stop?

**Strong follow-up:** At hash-build materialization, sort run generation/merge, merge-join build materialization, and raw Cross inner materialization.

---

## Level 2: How is an equality join executed?

**Ideal answer:**  
The engine detects equality predicates over a Cross, estimates side sizes, builds a hash table on the smaller side, streams the other side, then applies residual predicates. It falls back to sort-merge if the build side exceeds its budget.

**Concept tested:** Join mechanics.

**Wrong answer:** “It does a hash join in `O(N)`.”

**Follow-up:** What if neither side fits?

**Strong follow-up:** It sorts both sides externally and merges. It does not implement Grace hash partitioning.

---

## Level 3: What is external-sort I/O complexity?

**Ideal answer:**  
Run generation reads and writes all pages. Each materializing merge pass reads and writes all pages. The final streaming merge reads all pages. Asymptotically it is `O((N/B) log_(M/B)(N/B))` block transfers, with actual fan-in capped at 128.

**Concept tested:** External-memory model.

**Wrong answer:** “`O(N log N)`.”

**Follow-up:** What happens if memory is halved?

**Strong follow-up:** Initial runs are smaller, so there are more runs and potentially more merge passes. CPU comparisons may be similar in order, but I/O can increase by a full read/write pass.

---

## Level 3: Does projection pushdown reduce base-table I/O?

**Ideal answer:**  
Not in this row-store format. Every row’s columns share the same blocks, so the same table pages are read. It reduces decoding, allocation, intermediate width, hash memory, and scratch I/O.

**Concept tested:** Distinguishing logical from physical optimization.

**Wrong answer:** “Yes, it only reads projected columns.”

**Follow-up:** When would it reduce base I/O?

**Strong follow-up:** With columnar storage, vertical partitioning, covering indexes, or a physical format that permits skipping column regions.

---

## Level 3: What happens on hash-build overflow?

**Ideal answer:**  
The build callback returns a sentinel error, the partial table is cleared, and execution restarts as sort-merge. Memory is controlled, but already performed build-side I/O and CPU are wasted.

**Concept tested:** Failure-path cost.

**Wrong answer:** “It spills hash buckets.”

**Follow-up:** Better alternative?

**Strong follow-up:** Grace hash partitioning, adaptive pre-sampling, or a more accurate byte cost model.

---

## Level 4: Who owns a tuple?

**Ideal answer:**  
A tuple is an owned `Vec<Data>`. Scan constructs it, then moves it into callbacks. Materializing operators take ownership. Predicate evaluation borrows it. Projection and join concatenation may clone selected values.

**Concept tested:** Rust ownership.

**Wrong answer:** “Rust stores tuples on the stack.”

**Follow-up:** Where are strings stored?

**Strong follow-up:** `Data::String` contains an owned `String`; the string bytes are separately heap allocated.

---

## Level 4: How many allocations happen per row?

**Ideal answer:**  
At least one for the row’s `Vec<Data>` when it is materialized, plus one per decoded string. Projection/join concatenation can allocate another vector and clone strings. Exact allocation count depends on schema and plan.

**Concept tested:** Allocation awareness.

**Wrong answer:** “None because Rust has zero-cost abstractions.”

**Follow-up:** How would you reduce this?

**Strong follow-up:** Batch/column vectors, arenas, row-buffer reuse, string offsets into owned blocks, dictionaries, and late materialization.

---

## Level 4: Why is unsafe used in disk reads?

**Ideal answer:**  
To set a byte vector’s length without first zero-filling it before `read_exact` overwrites every byte. Correctness requires that no uninitialized byte is observed and that failed reads propagate before parsing.

**Concept tested:** Sound unsafe reasoning.

**Wrong answer:** “Unsafe makes Rust faster.”

**Follow-up:** Could you avoid it?

**Strong follow-up:** Yes, with initialized resize, `MaybeUninit`, or newer APIs for spare capacity. The simpler safe version may perform extra initialization.

---

## Level 5: What is the biggest correctness risk?

**Ideal answer:**  
The multi-key sort-elimination rule. Approximate density near one is not proof that the first key is unique, so removing later-key ordering can be incorrect. I would make elimination conservative.

**Concept tested:** Honesty and optimizer correctness.

**Wrong answer:** “Rust guarantees correctness.”

**Follow-up:** Why may statistics guide join order but not remove a sort?

**Strong follow-up:** A wrong join estimate affects performance while preserving relational semantics. Removing a required sort changes observable output order.

---

## Level 5: What is the actual bottleneck?

**Ideal answer:**  
It is workload-dependent. Large spilling queries are likely simulator-I/O-bound; selective scans and in-memory joins may be allocation/deserialization/hash-bound. I would use simulator metrics plus CPU and allocation profiles to prove it.

**Concept tested:** Measurement discipline.

**Wrong answer:** “Disk is always the bottleneck.”

**Follow-up:** What evidence would distinguish them?

**Strong follow-up:** Compare simulated I/O time to process CPU time; profile cycles, allocations, cache misses, and run with varying block batches and memory limits.

---

## Level 5: How would you process 1 TB?

**Ideal answer:**  
Streaming scan/filter/project and external sort scale in principle, but the current raw Cross, duplicate merge groups, and scratch allocation need strengthening. I would add partitioned hash joins, bounded skew handling, formal extent allocation, compact batches, and stronger memory accounting.

**Concept tested:** Scalability without bluffing.

**Wrong answer:** “The code already handles any size because it is out-of-core.”

**Follow-up:** How much temporary space might sort need?

**Strong follow-up:** Approximately one data-sized set of runs per active generation/pass, with old and new runs potentially coexisting unless extents are safely recycled.

---

# 23. Interviewer traps

## “Your hash join is `O(N)`, so why use sort-merge?”

Answer:

> Average hash CPU complexity is linear only if the build fits and hashing behaves well. Here the process has a hard memory limit. Sort-merge gives bounded-memory behavior via external sorting, at the cost of extra passes.

## “Are you copying every tuple?”

Answer:

> Rows are moved through streaming callbacks, so not every operator copies them. Projection and join concatenation create new rows and clone selected values; string clones are expensive. Sort/hash build take ownership without cloning the incoming row itself.

## “Why not use indexes?”

Answer:

> The provided physical interface exposes table block files and query statistics, not persistent index structures. The current engine scans source files. An index would require a supplied or constructed persistent access path and an optimizer cost model.

## “Does your 1024-block read reduce blocks transferred?”

Answer:

> No. It reduces command/system-call overhead and encourages sequential transfers. The number of table blocks remains the same.

## “Is `target-cpu=native` used?”

Answer:

> No. It was removed because only `database/` is submitted and portable builds matter.

## “Do you use temporary files?”

Answer:

> No host temporary files. Scratch runs use anonymous blocks through the simulator.

## “Does the OS page cache invalidate the benchmark?”

Answer:

> The assignment’s score comes from the simulator’s logical I/O metrics as well as process CPU, so simulator block requests remain visible even if host files are cached. Wall time alone would still be affected by host caching.

## “Why not mmap?”

Answer:

> The database is required to use a pipe-based block protocol. It does not have direct table-file access.

---

# 24. Benchmark strategy

## Workload matrix

Test:

- Tiny tables
- Fits in RAM
- Slightly exceeds sort/hash budget
- Much larger than RAM
- Narrow numeric rows
- Wide string rows
- Selectivity: 0%, 1%, 50%, 100%
- Unique and highly duplicated join keys
- Balanced and heavily skewed joins
- Memory limits: 64, 128, 256, 512 MB
- Different block and batch sizes
- Sorts producing 1, 2, 127, 128, and 129+ runs

## Measurements

- Database CPU time
- End-to-end wall time
- Simulator reads/writes
- Blocks processed
- Seek/rotational/transfer time
- Peak RSS and virtual memory
- Scratch blocks written
- Number of sort runs and passes
- Hash-build rows/bytes
- Allocations and allocated bytes
- Cache misses and branch misses

## Tools

- Release build: `cargo build --release`
- `perf stat`, `perf record`
- Callgrind/KCacheGrind
- Heap profiler such as heaptrack or DHAT where compatible
- Existing `run_tests.py`
- Simulator metrics emitted by disk process

## Avoid misleading results

- Report compiler/toolchain version.
- Pin CPU frequency/governor where possible.
- Repeat runs and report distributions.
- Separate cold and warm host-cache experiments.
- Do not compare different machines as if equivalent.
- Use identical query/data/config/memory limits.
- Distinguish simulator I/O time from wall time.
- Never benchmark debug builds as production performance.

---

# 25. Spoken project explanations

## 30 seconds

> I built a memory-bounded query execution engine in Rust for a custom block-based disk simulator. It consumes a JSON relational plan supporting scans, filters, projections, sorting, and cross products. I added pipelined execution, predicate and projection pushdown, equality hash joins, statistics-based join ordering, and external merge sort using anonymous scratch blocks when data exceeds RAM. The interesting part was balancing owned Rust rows and safe streaming against allocation overhead and strict process-memory and I/O limits.

## One minute

> The engine is a single-threaded Rust process connected to a monitor and disk simulator through fixed file descriptors. Tables are row-encoded in fixed-size blocks, so scans read contiguous block batches and decode rows into `Vec<Data>`. Unary operators are push-pipelined through callbacks, while blocking operators materialize only the state they need: hash join stores an estimated smaller build side, and sort uses a bounded row buffer, spills sorted runs to simulator scratch blocks, then performs a bounded-fan-in heap merge. The optimizer propagates required columns, pushes local predicates, estimates selectivity from statistics, and forms a greedy left-deep join order. I also optimized buffer reuse, projected decoding, fused scan filtering, hash-key representation, batched scratch I/O, and buffered result formatting. It is not fully production-grade: raw Cartesian products and highly skewed merge groups still need stronger out-of-core handling.

## Two-to-five minutes

> The assignment provides a monitor, a simulated block device, table metadata, and a JSON query tree. My database process receives one query, asks the monitor for its memory limit, optimizes the tree, and streams results back for validation.
>
> Physically, each table is a contiguous range of fixed-size blocks. Rows are packed within a block and the last two bytes give the row count. `DiskClient` sends commands such as “get block start count” through a buffered pipe and reuses byte buffers for responses.
>
> Internally, a tuple is an owned `Vec<Data>`. The execution API is callback-driven: a scan produces an owned row and invokes its parent closure. That lets filters and projections pipeline without storing complete intermediate relations. The scan has specialized filtered/projected paths so it can avoid decoding and allocating values that will never be used.
>
> For joins, I detect equality predicates over a Cross. I use statistics to choose the smaller side, build an in-memory hash table, and stream the probe side. Duplicate keys retain all matching build rows. If the build is estimated or observed to exceed its budget, I switch to sort-merge: each side is externally sorted, then merge cursors advance through equal keys.
>
> Sorting is the main explicitly external-memory algorithm. Rows fill a bounded memory buffer, are sorted with `sort_unstable_by`, serialized into scratch runs, and merged with a heap. The merge fan-in is capped so thousands of cursors cannot exhaust the memory limit.
>
> From a Rust perspective, ownership is useful because each row has exactly one owner as it moves through the pipeline; materializing operators explicitly take ownership. Plans and schemas are borrowed, and predicate columns are resolved once to indexes. The main performance cost of the representation is allocation: every row has a vector and every string is separately owned, while projection and joins can clone strings.
>
> The design is strong for scans, selective pipelines, equality joins whose build fits, and external sorts. The main weaknesses I would address next are partitioned hash join, bounded handling of duplicate merge groups and raw Cross, compact vectorized batches, and making sort elimination correctness-conservative.

---

# 26. Resume bullets

- Built a memory-bounded query execution engine in Rust over a block-based disk simulator, implementing pipelined scan/filter/project execution, equality hash joins, sort-merge fallback, and external merge sort using anonymous scratch storage.
- Developed statistics-driven query optimizations including predicate pushdown, projection pruning, required-column propagation, and greedy multiway join reordering while preserving duplicate and ordering semantics.
- Optimized systems performance through reusable block buffers, batched sequential I/O, fused scan filtering/projection, bounded merge fan-in, compact numeric hash keys, and buffered zero-allocation result formatting.

---

# 27. Final cheat sheet

## Assignment

Execute JSON relational plans under strict RAM, process, and file-I/O constraints.

## Operators

`Scan`, `Filter`, `Project`, `Sort`, `Cross`.

No aggregation or SQL parser.

## Execution model

Push-based tuple pipeline with blocking materialization at joins/sorts/cross.

## Core Rust structures

```text
Row = Vec<Data>
Schema = columns + types + name→index map
ExecCtx = memory budgets + scratch positions
HashTable = numeric/generic key maps
SortedRun = scratch extent
RunCursor = prefetched run reader
```

## Ownership

- Rows move between operators.
- Hash/sort/cross own materialized rows.
- Plans/config are borrowed.
- Projection/join can clone values.

## CPU complexity

- Scan/filter/project: linear
- Hash join: average linear plus output
- Cross: multiplicative
- Sort: `O(N log N)`
- Merge: `O(N log k)`

## I/O complexity

- Scan: one full pass
- In-memory hash join: one pass per side
- External sort: run read/write plus merge passes
- Sort-merge: external sorts plus merge/build-run I/O

## Important optimizations

- Block batching
- Buffer reuse
- Projection pruning
- Filter fusion
- Predicate pushdown
- Greedy join reordering
- Hash join
- External sort
- Bounded merge fan-in
- Prefetch
- Buffered output

## Biggest likely bottleneck

Large query: simulator I/O and scratch passes.  
In-memory/selective query: allocation, decoding, hashing, and string copies.

## Biggest trade-off

Owned `Vec<Data>` rows simplify safe execution but increase allocation, row size, pointer chasing, and cloning.

## Biggest correctness concern

Approximate-density-based multi-key sort elimination is not logically safe.

## Biggest scalability concerns

- Raw Cross materialization
- Duplicate merge groups
- No Grace hash join
- Approximate memory accounting
- Scratch allocation assumptions

## Rust concepts you must know

- Ownership and moves
- Borrowing/lifetimes
- `Vec` capacity/reallocation
- `String` ownership
- `Box` for recursive ASTs
- closures and trait objects
- generics/monomorphization
- `Result` propagation
- RAII
- unsafe initialization invariants

## Database concepts you must know

- Block/page I/O
- Predicate and projection pushdown
- Cardinality/selectivity estimation
- Hash join
- Sort-merge join
- Nested-loop join
- External sorting
- Pipelining vs materialization
- Row vs column layout
- Join skew

## Systems concepts you must know

- CPU/RAM/storage hierarchy
- sequential vs random I/O
- buffering
- working set vs peak memory
- cache locality
- syscall overhead
- memory bandwidth
- profiling discipline
- resource limits
- single-threaded trade-offs

---

# 10 things you must explain without looking at code

1. The exact monitor → database → disk process and FD protocol.
2. Why this is out-of-core and which paths are genuinely memory-bounded.
3. Why execution is a push callback pipeline rather than a pull iterator.
4. The full lifecycle and ownership of one `Row`.
5. How equality hash join is detected, built, probed, and abandoned on overflow.
6. How external-sort runs are generated and merged, including its I/O model.
7. Why projection pushdown saves CPU/RAM but not base row-store pages.
8. Where allocations and string clones occur.
9. The main correctness/scalability weaknesses you would fix.
10. How you would prove the bottleneck with simulator metrics and CPU/memory profiling.

# Mock Quant Developer interview — Question 1

You have 90 seconds:

> Explain the exact path of one table row from its encoded bytes on disk until it appears in the monitor output. At each stage, state who owns the data, whether an allocation or copy occurs, and whether the operation is pipelined or materialized.