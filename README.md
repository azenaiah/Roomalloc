EXAM SECTION & ROOM ASSIGNMENT ENGINE (ITE 14 COURSE PROJECT)
=============================================================

1. OVERVIEW
-----------
This project implements a modular C11 scheduling engine for university exam
sections and room capacity planning. It demonstrates Searching (Linear vs.
Binary with automated break-even dispatch), Sorting (Insertion, Merge, Heap,
and Quick Sort), Open-Addressing Hashing (linear probing with tombstones and
load-factor sweeps), and Room Allocation (0/1 Knapsack solved via Greedy
Largest-Fit-First vs. exact Meet-in-the-Middle Divide-and-Conquer).

Repository Layout:
  include/engine.h    - Public opaque API boundary and shared types
  core/internal.h     - Internal ExamEngine layout, comparators, timing helpers
  core/engine.c       - Lifecycle, dynamic array pool, removal, CSV loader
  core/search.c       - Linear search, Binary search, search_decide framework
  core/sort.c         - Insertion, Merge, Heap, and Median-of-Three Quick Sort
  core/hash.c         - Open-addressing hash table, probing, tombstones, rehash
  core/allocator.c    - RoomPlan Greedy heuristic vs. Meet-in-the-Middle DnC
  app/main.c          - Interactive/demo driver (synthetic seed or CSV input)
  app/bench.c         - Empirical benchmark harness for all 4 rubric criteria
  Makefile            - Cross-platform build script (MinGW, MSYS2, Linux/macOS)


2. TEAM ROLES & ACCOUNTABILITY
------------------------------
Role A: Search Architect (core/search.c)
  - Implements Linear Search (O(n)) and lower-bound Binary Search (O(log n))
    with tolerance-range matching and explicit edge-case guards (empty pool,
    single element, duplicates, missing keys, unsorted binary guard).
  - Designs and validates search_decide(n, query_count, is_sorted), comparing
    linear batch cost q*(n/2) against sort+binary cost n*log2(n) + q*log2(n).

Role B: Sort & Measure Engineer (core/sort.c, app/bench.c)
  - Implements Insertion Sort, recursive Merge Sort, in-place Heap Sort, and
    Median-of-Three Quick Sort with insertion cutoff and O(log n) stack depth.
  - Maintains CmpCtx instrumentation (comparisons, swaps, aux_bytes, clock()
    elapsed_ms) and benchmarks all four algorithms across Random, Sorted, and
    Reverse distributions.

Role C: Hash & Integration Lead (include/engine.h, core/engine.c, core/hash.c, app/main.c)
  - Enforces opaque ExamEngine encapsulation through include/engine.h.
  - Implements the power-of-two open-addressing hash table using Murmur3
    avalanche hashing, linear probing, lazy tombstone deletion, automatic
    rehashing at 0.70 effective load, and backing-array index synchronization.
  - Integrates CSV ingestion, driver workflows, and load-factor sweeps across
    alpha in [0.25, 0.90].

Role D: Divide-and-Conquer & Greedy Analyst (core/allocator.c)
  - Formulates single-room exam packing (RoomPlan) as a constrained 0/1
    Knapsack problem minimizing wasted seats with priority_score tie-breaking.
  - Implements both the O(n log n) Greedy Largest-Fit-First heuristic and the
    exact O(n * 2^(n/2)) Meet-in-the-Middle Divide-and-Conquer solver, and
    evaluates optimality vs. runtime trade-offs.


3. DATA STRUCTURES & COMPLEXITY SUMMARY
---------------------------------------
ExamEngine (opaque handle, defined in core/internal.h):
  - Dynamic contiguous array `sections` (2x geometric growth) storing active
    ExamSection records, paired with an `is_sorted_by_seats` invariant flag.
  - Open-addressing `hash_table` of `HashSlot` entries (SLOT_EMPTY,
    SLOT_OCCUPIED, SLOT_TOMBSTONE) mapping unique `course_id` keys to their
    current index in `sections` for O(1) average lookup and swap-with-last
    deletion.

ExamSection:
  - Fixed-size record storing `course_id` (uint32_t), `course_code` (char[24]),
    `seat_count` (uint16_t), `priority_score` (uint16_t), `timeslot_id`
    (uint8_t), and `proctors_req` (uint8_t).

RoomPlan:
  - Fixed-capacity result container holding up to MAX_ROOM_SECTIONS (32)
    assigned ExamSection records, `room_capacity`, `seats_used`,
    `seats_wasted`, and `total_score`.

CmpCtx:
  - Instrumentation struct passed across API calls to track `comparisons`,
    `swaps`, `probes`, `aux_bytes`, and `elapsed_ms`.

SubsetState (internal to core/allocator.c):
  - Compact subset-sum descriptor (`seats`, `score`, `mask`) used by the
    Meet-in-the-Middle Divide-and-Conquer allocator.

Asymptotic Summary:
  - Linear Search:          Best Omega(1) | Avg Theta(n)       | Worst O(n)
  - Binary Search (sorted): Best Omega(1) | Avg Theta(log n)   | Worst O(log n)
  - Insertion Sort:         Best Omega(n) | Avg Theta(n^2)     | Worst O(n^2)
  - Merge Sort:             Best Omega(n log n) | Avg/Worst Theta(n log n), O(n) aux
  - Heap Sort:              Best/Avg/Worst Theta(n log n), O(1) aux
  - Quick Sort (med-of-3):  Best/Avg Theta(n log n) | Worst O(n^2), O(log n) stack
  - Hash Insert/Find/Del:   Avg O(1 / (1 - alpha)) | Worst O(m)
  - Greedy RoomPlan:        Theta(n log n) time, O(n) aux
  - DnC RoomPlan (MitM):    O(n * 2^(n/2)) time, O(2^(n/2)) aux (capped at 32)


4. HOW TO BUILD AND RUN
-----------------------
Prerequisite: GCC (e.g., MSYS2 MinGW64 gcc in PATH on Windows, or gcc on
Linux/macOS). Run all commands from the repository root folder.

Option A: Using Make
  Windows CMD or PowerShell (with MinGW):
    mingw32-make
    mingw32-make run-demo
    mingw32-make run-bench
    mingw32-make clean

  MSYS2 / Git Bash / Linux / macOS:
    make
    make run-demo
    make run-bench
    make clean

Option B: Using Windows Command Prompt (CMD) without Make
  Build demo:
    gcc -std=c11 -Wall -Wextra -Werror -Wpedantic -O2 -Iinclude core/engine.c core/hash.c core/sort.c core/search.c core/allocator.c app/main.c -o exam_demo.exe

  Build benchmark harness:
    gcc -std=c11 -Wall -Wextra -Werror -Wpedantic -O2 -Iinclude core/engine.c core/hash.c core/sort.c core/search.c core/allocator.c app/bench.c -o exam_bench.exe

  Run:
    exam_demo.exe
    exam_bench.exe

Option C: Using Windows PowerShell without Make
  Build demo:
    gcc -std=c11 -Wall -Wextra -Werror -Wpedantic -O2 -Iinclude core/engine.c core/hash.c core/sort.c core/search.c core/allocator.c app/main.c -o exam_demo.exe

  Build benchmark harness:
    gcc -std=c11 -Wall -Wextra -Werror -Wpedantic -O2 -Iinclude core/engine.c core/hash.c core/sort.c core/search.c core/allocator.c app/bench.c -o exam_bench.exe

  Run:
    .\exam_demo.exe
    .\exam_bench.exe

Optional CSV Input for exam_demo:
  You may pass a CSV file as the first argument:
    exam_demo.exe sections.csv          (CMD)
    .\exam_demo.exe sections.csv        (PowerShell)
    ./exam_demo sections.csv            (MSYS2 / Linux / macOS)

  Expected CSV format (header/comment lines are skipped automatically):
    course_id,course_code,seat_count,priority_score,timeslot_id,proctors_req
    2001,CS101,120,20,1,3
    2002,MATH201,95,15,1,2