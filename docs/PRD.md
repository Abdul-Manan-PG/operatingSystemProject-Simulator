# PRD.md: Product Requirements Document

**Product:** Memory Allocation & Synchronization Simulator
**Course:** Operating Systems Lab, Semester Project
**Instructor:** Mr. Waleed Tariq, Department of CS, UET Lahore (New Campus)
**Proposal date:** 15 December 2026

---

## 1. Overview

The simulator models how an operating system allocates, tracks and reclaims main memory across competing processes. It combines contiguous allocation policies (First, Best and Worst Fit), reclamation (coalescing and compaction) and thread-level synchronization (POSIX threads, mutexes, counting semaphores). A React web interface plays every step as an animation so that students can *see* the OS concepts, not only read about them.

## 2. Problem statement

OS memory-management and synchronization concepts are abstract. Textbook diagrams are static, and real kernel code is too complex for a first course. Students need a small, correct, visible system where they can trigger a concept, watch it happen step by step, and compare outcomes.

## 3. Goals

1. Implement the algorithms and primitives named in the proposal correctly in C on Ubuntu Linux.
2. Make the internal behaviour *visible* through step-by-step animations driven by real backend events.
3. Keep the interface simple: menus and guided lessons, with no required OS knowledge to operate it.
4. Demonstrate thread safety, including a reproducible before/after race condition.
5. Provide measurable comparisons between allocation policies.

### Non-goals

- Paging, segmentation or virtual memory.
- Real kernel memory management (the pool is simulated metadata).
- Multi-user or networked deployment.
- Persistence between runs (no database).

## 4. Users

| User | Need |
|---|---|
| Student (primary) | Learn how allocation, fragmentation and synchronization work by experimenting |
| Instructor (demo audience) | See a correct implementation and a clear end-to-end demonstration |
| Team members | A clean modular codebase they can build and test in parallel |

## 5. Scope and feature map

| ID | Feature | Proposal source | Owner |
|---|---|---|---|
| F1 | Memory init, partition tracking, First/Best/Worst Fit | Hanan's module | Abdul Hanan |
| F2 | Deallocation and automatic coalescing | Saif's module | Saif ur Rehman |
| F3 | Process (PID) management, fragmentation analysis, statistics | Manan's module | Abdul Manan |
| F4 | Compaction (defragmentation) | Saif's module | Saif ur Rehman |
| F5 | Multithreading, producer-consumer queue, counting semaphores | Ali's module | Ali Hussnain |
| F6 | Mutex locks and thread-safe table, race demo | Ali's module | Ali Hussnain |
| F7 | Integrated demo and policy comparison | Practical demonstration | All |
| F8 | UI framework, event player, API server | CLI/GUI layout | Abdul Manan (lead) |

## 6. Functional requirements

Priority: **M** = must, **S** = should, **C** = could.

### 6.1 Memory pool and partitions (F1)

| ID | Requirement | Pri |
|---|---|---|
| FR-1 | User can configure total pool size at startup (default 1000 KB) | M |
| FR-2 | System keeps a partition table: start, size, state (free/used), owner PID | M |
| FR-3 | Pool starts as one single free block | M |

### 6.2 Allocation (F1)

| ID | Requirement | Pri |
|---|---|---|
| FR-4 | Support First Fit, Best Fit, Worst Fit, switchable at runtime | M |
| FR-5 | Request carries PID and size. A larger chosen hole is split, remainder stays free. An exact fit leaves no zero-size block | M |
| FR-6 | Failed requests report the reason: *insufficient memory* vs *fragmented* | M |
| FR-7 | Allocation never overlaps blocks or exceeds pool bounds | M |

### 6.3 Reclamation (F2, F4)

| ID | Requirement | Pri |
|---|---|---|
| FR-8 | Blocks are freed when a process releases memory or terminates; double free is ignored with a warning | M |
| FR-9 | Freed blocks merge automatically with free neighbours on both sides | M |
| FR-10 | Compaction can be triggered manually; optional auto-compaction when allocation fails due to fragmentation | M |
| FR-11 | Compaction moves used blocks to one end, merges free space, and updates all addresses | M |

### 6.4 Process management and statistics (F3)

| ID | Requirement | Pri |
|---|---|---|
| FR-12 | Each simulated process has a unique PID, requested size, and state (waiting, running, terminated) | M |
| FR-13 | Processes can be created, listed and terminated by PID | M |
| FR-14 | System tracks which blocks belong to which PID | M |
| FR-21 | Report total, used, free, number of free blocks, largest free block | M |
| FR-22 | Compute external fragmentation: `1 − largest_free / total_free` (0 when no free memory) | M |
| FR-24 | Report allocation success count, failure count, compaction count | M |
| FR-25 | Compare the three policies on the same seeded workload | S |

### 6.5 Concurrency (F5, F6)

| ID | Requirement | Pri |
|---|---|---|
| FR-15 | Each simulated process runs as its own POSIX thread issuing requests | M |
| FR-16 | A mutex guards every access to the partition table and statistics | M |
| FR-17 | Requests pass through a bounded producer-consumer queue (producers: process threads; consumer: allocator thread) | M |
| FR-18 | Queue uses two counting semaphores (`empty`, `full`) plus a mutex | M |
| FR-19 | Compaction holds exclusive access; no allocation or free runs during it | M |
| FR-20 | Shutdown joins all threads and releases all resources with no leaks | M |
| FR-30 | Unsafe mode (mutex deliberately disabled) makes a race reproducible for teaching | M |

### 6.6 Visualization and interface (F8)

| ID | Requirement | Pri |
|---|---|---|
| FR-26 | Live memory map: address ranges, sizes, status, PID, proportional widths | M |
| FR-27 | Event log of allocations, frees, merges, compactions, failures | M |
| FR-28 | Terminal CLI menu as a baseline interface (fallback) | M |
| FR-29 | React web UI with guided lessons, sandbox and compare pages | M |
| FR-31 | Playback controls: Play, Pause, Step, Reset, Speed | M |
| FR-32 | Each lesson has an explanation panel and a "Predict first" prompt | S |
| FR-33 | Every backend event has a defined animation (see `animation.md`) | M |
| FR-34 | "Reduce motion" setting converts animations to instant updates | S |
| FR-35 | Export statistics as CSV | C |

## 7. Non-functional requirements

| ID | Requirement |
|---|---|
| NFR-1 | Platform: Ubuntu Linux, C11, pthreads, POSIX semaphores |
| NFR-2 | Zero data races and zero deadlocks in safe mode (verified by Helgrind and ThreadSanitizer plus a stress test) |
| NFR-3 | Deterministic, seedable workload generator so results are reproducible |
| NFR-4 | The pool is a metadata table, not real `malloc` regions |
| NFR-5 | UI stays responsive: snapshots are copied under the lock, so drawing never blocks allocation |
| NFR-6 | Modular code: one source file per module, a single shared header as the contract |
| NFR-7 | Clear error messages and input validation on every endpoint and CLI prompt |
| NFR-8 | Build warning-free with `-Wall -Wextra -Wpedantic` |
| NFR-9 | Animation never misrepresents ordering: pacing is done by the backend, not faked in the browser |
| NFR-10 | Zero Valgrind leaks on normal runs and on shutdown |
| NFR-11 | Works in the latest Chrome and Firefox |

## 8. System design summary

- **Backend:** C library of modules, started by `main.c`, exposing REST (commands) and WebSocket (events).
- **Frontend:** React + Vite + TypeScript, one module per lesson, shared visual components, event-driven animation player.
- **Contract:** `memsim.h` (C structs and functions), the snapshot JSON and the event schema. Details in `context.md` and `animation.md`.

## 9. User flows

1. **Learn:** open a lesson, read the objective, make a prediction, press Play, watch the animation, read the takeaway.
2. **Explore:** open Sandbox, create processes, change policy, terminate processes, trigger compaction, toggle step mode.
3. **Compare:** pick a seed and workload, run all three policies in Fast mode, read the result charts.
4. **Demonstrate:** run the guided full demo (L8) with captions.

## 10. Acceptance criteria

The project is accepted when all of the following hold:

1. Every scenario in `scenario.md` passes its expected result.
2. All *Must* functional requirements are implemented.
3. Helgrind, TSan, ASan and Valgrind report zero issues in safe mode.
4. Lessons L1 to L7 animate every event type they use, matching `animation.md`.
5. The unsafe mode reliably produces a detected race, and safe mode never does (100 consecutive runs).
6. The full demo (L8) runs start to finish in under 6 minutes without manual fixes.
7. The CLI fallback can run the full demonstration without the web UI.

## 11. Risks and mitigations

| Risk | Impact | Mitigation |
|---|---|---|
| Frontend and backend developed in parallel drift apart | Integration delays | Freeze `memsim.h`, snapshot JSON and event schema in Phase 0; frontend uses mock events |
| Deadlock between queue lock and pool lock | Demo failure | Fixed lock order and never sleeping on a semaphore while holding the pool mutex (`rules.md`) |
| UI lags behind a fast backend | Wrong visuals | Backend `pace()`, plus snapshot resync |
| Race demo is not reproducible | Weak L7 | Deliberate delay inside the critical section in unsafe mode |
| Time runs short | Missing features | Priority order in `plan.md` section 5 |
| C JSON/HTTP handling bugs | Broken API | Use vendored `mongoose` and `cJSON`, never hand-escape |

## 12. Open items to resolve

1. Roll number `2024-CS-642` appears for two members in the proposal. Correct before submission.
2. Project title differs between the title ("Memory Allocation & Synchronization Simulator") and the description ("Memory Block Allocation Simulator"). Pick one name.
3. GUI is delivered as the React web UI. CLI remains as the fallback. Confirm this satisfies "CLI/GUI" with the instructor.

## 13. Glossary

| Term | Meaning |
|---|---|
| Hole | A contiguous free block |
| Split | Dividing a hole into an allocated part and a leftover hole |
| Coalescing | Merging adjacent free blocks |
| Compaction | Moving used blocks together to merge all free space |
| External fragmentation | Free memory scattered in pieces too small to use |
| Producer-consumer | Pattern where producers add items to a bounded buffer and consumers remove them |
| Counting semaphore | Integer synchronization primitive used to count available slots or items |
| Mutex | Lock providing mutual exclusion over a critical section |
| Critical section | Code that touches shared state and must not run concurrently |
