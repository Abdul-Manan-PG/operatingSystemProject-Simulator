# plan.md: Work Division and Delivery Plan

## 1. Delivery model

Each feature is delivered in the same three steps, in this order, before the next feature starts:

```
 1. BACKEND   →   2. UI SCENARIO   →   3. TESTING   →  (feature done)  →  next feature
```

1. **Backend:** C module(s), API endpoints, events emitted.
2. **UI scenario implementation:** the lesson page and its animations, first against mock events, then against the live backend.
3. **Testing:** the feature's scenarios as automated tests, plus memory-safety and race checks, plus the animation checklist.

A feature is finished only when it meets the Definition of Done in `rules.md` section 8. Work on the next feature starts after that.

Duration is shown in **working weeks** so the plan can be fitted to the actual deadline. Adjust the lengths if the submission date is tighter.

## 2. Team and roles

| Member | Backend ownership | Frontend / test role |
|---|---|---|
| **Abdul Hanan** | `memory.c`, `alloc.c` (pool, partitions, fit policies) | L1, L2 lesson UI. Allocation tests |
| **Ali Hussnain** | `queue.c`, `threads.c` (pthreads, mutex, semaphores) | L6, L7 lesson UI. Concurrency tests |
| **Saif ur Rehman** | `free.c` (dealloc, coalesce, compact) | L3, L5 lesson UI. Reclamation tests |
| **Abdul Manan** | `process.c`, `stats.c`, `api.c`, `events.c` | Frontend shell, EventPlayer, shared components, L4, L8, Compare. Integration tests |

Because the backend and the lesson UI of a feature may belong to different people, the owner of the backend feature also **reviews** the matching UI, since they know what the events mean.

## 3. Phase 0: Foundation (before any feature)

**Goal:** everyone can build, run and agree on the contracts.

| Task | Owner |
|---|---|
| Create repo, folder layout, `.gitignore`, Makefile, vendor libraries | Manan |
| Freeze `memsim.h` (structs, API) | Hanan + Ali + Saif + Manan |
| Freeze snapshot JSON, event schema, REST contract | Manan (all review) |
| Backend skeleton: `main.c`, empty modules, `emit_event`, `pace`, HTTP server returning a hard-coded snapshot | Manan |
| Frontend skeleton: Vite app, layout, `useSimulator`, `EventPlayer`, `MemoryBar`, mock mode | Manan |
| Write mock event files for all lessons from `scenario.md` | Each member for their own lessons |
| Set up memory/race tooling (`make tsan`, `make asan`, Valgrind) | Ali |
| Agree on PR and review process | All |

**Exit criteria:** `make` builds with zero warnings, `npm run dev` shows the layout and replays a mock lesson, all four members can run both, and the contracts are merged to `main`.

## 4. Feature phases

Legend: **BE** = backend, **UI** = lesson page and animations, **T** = testing.

---

### Phase 1: F1 Allocation (L1, L2) · ~1.5 weeks

**Feature:** memory init, partition tracking, First/Best/Worst Fit.
**Scenarios:** S-01, S-02, S-14 (allocation-related rows).
**Lead:** Abdul Hanan.

**Step 1: Backend**
- `pool_init`, partition list with stable block ids, split on allocation (Hanan)
- First, Best, Worst Fit with deterministic tie-breaking (R-M8) (Hanan)
- Failure reasons `FRAGMENTED` / `INSUFFICIENT` returned (Hanan)
- Emit `FIT_SCAN`, `FIT_CHOSEN`, `BLOCK_SPLIT`, `ALLOC_FAILED` (Hanan)
- Endpoints: `/api/init`, `/api/process` (direct allocation for now), `/api/policy`, `/api/snapshot`, `/api/scenario/L1,L2` (Manan)
- Minimal `stats.c` for used/free (Manan)

**Step 2: UI scenario**
- `MemoryBar` with split animation, scan cursor, hole highlight (Manan, shared)
- L1 page: new-process form, request token, split animation, explain panel (Hanan)
- L2 page: three stacked bars, parallel scan, comparison strip, predict-first prompt (Hanan)
- Switch from mock events to live events

**Step 3: Testing**
- Unit tests: S-01, S-02 numbers (all three policies), exact-fit, size 0, size > pool, tie-breaking
- Invariant check R-M1 to R-M3, R-M5, R-M6 after every allocation
- Randomised seeded allocations with invariant checks
- Valgrind and ASan clean
- Animation checklist for L1 and L2

**Exit criteria:** S-01, S-02 and the allocation rows of S-14 pass as automated tests. L1 and L2 play correctly on the live backend. Final visual state equals snapshot.

---

### Phase 2: F2 Deallocation and Coalescing (L3) · ~1 week

**Feature:** free blocks and merge adjacent free blocks automatically.
**Scenarios:** S-04, S-14 (double free).
**Lead:** Saif ur Rehman.

**Step 1: Backend**
- `pool_free`: free all blocks of a PID, ignore double free with warning (Saif)
- Coalescing with left, right and both neighbours (Saif)
- Emit `BLOCK_FREED`, `BLOCK_MERGED` (with `side`) (Saif)
- Endpoint `DELETE /api/process/:pid`, scenario preset L3 (Manan)

**Step 2: UI scenario**
- Merge animation: border dissolve, width sum, label "100 + 50 + 70 = 220" (Saif)
- L3 page: four preset cases (no neighbour, left, right, both), Terminate action (Saif)

**Step 3: Testing**
- S-04 exact numbers at each of the three steps
- Invariant R-M4 (no adjacent free blocks) after every free
- Free in every order for N processes (permutation test), always ends as one block
- Double free and unknown PID
- Valgrind, ASan clean. Animation checklist for L3

**Exit criteria:** S-04 passes, R-M4 holds in randomised tests, L3 animates all four merge cases.

---

### Phase 3: F3 Process Management, Fragmentation Analysis, Statistics (L4) · ~1 week

**Feature:** PID tracking, fragmentation metric, live stats, failed-request explanation.
**Scenarios:** S-03, S-11, S-12.
**Lead:** Abdul Manan.

**Step 1: Backend**
- `process.c`: PID table (create, list, terminate, duplicate PID rejected) (Manan)
- `stats.c`: used, free, free blocks, largest free, external fragmentation, success/failure counters (Manan)
- Emit `STATS_UPDATED` after every mutation (Manan)
- Endpoints: `/api/processes`, snapshot stats fields, `/api/scenario/L4` (Manan)

**Step 2: UI scenario**
- `StatsPanel`, fragmentation gauge, `EventLog` (Manan)
- Process panel: create, list, terminate (Manan)
- L4 page: failed-request animation (bounce and shake), total-free vs largest-block bracket (Manan)

**Step 3: Testing**
- S-03: 75% fragmentation, `FRAGMENTED` reason, failure counter
- Fragmentation formula edge cases (no free memory → 0, one free block → 0)
- S-11: lifecycle incl. PID 999 → 404, duplicate PID → 409
- `used + free = total` always holds (R-M3)
- Animation checklist for L4

**Exit criteria:** S-03, S-11, S-12 pass. L4 shows the correct reason and numbers. Sandbox page lets the user create and terminate processes with live stats.

---

### Phase 4: F4 Compaction (L5) · ~1 week

**Feature:** manual and automatic compaction.
**Scenarios:** S-05, S-06.
**Lead:** Saif ur Rehman.

**Step 1: Backend**
- `pool_compact`: move used blocks to the low end in address order, merge free space, update owner base addresses (Saif)
- Auto-compaction option: on `FRAGMENTED` failure, compact then retry once (Saif + Hanan)
- Emit `COMPACT_START`, `BLOCK_MOVED`, `COMPACT_END` (Saif)
- Endpoint `/api/compact`, auto-compaction setting, scenario preset L5 (Manan)

**Step 2: UI scenario**
- Slide animation with address counter, "allocation paused" banner, free-space merge (Saif)
- L5 page, including the "fail, compact, retry" flow from L4 (Saif)
- Fragmentation gauge falling to 0% (Manan)

**Step 3: Testing**
- S-05 exact layout and counts
- S-06 fail → compact → retry succeeds
- Invariants R-M1 to R-M6 after compaction, including `BLOCK_MOVED` count equals blocks that actually changed address
- Compaction on already-compact pool does nothing (no events other than start/end)
- Valgrind, ASan clean. Animation checklist for L5

**Exit criteria:** S-05, S-06 pass. L5 animation final state matches snapshot.

---

### Phase 5: F5 Multithreading and Producer-Consumer Queue (L6) · ~1.5 weeks

**Feature:** process threads, bounded queue, counting semaphores, allocator worker thread.
**Scenarios:** S-07, S-10.
**Lead:** Ali Hussnain.

**Step 1: Backend**
- `queue.c`: bounded buffer with `empty`/`full` semaphores and queue mutex (Ali)
- `threads.c`: one pthread per simulated process, allocator consumer thread, hold-time then free (Ali)
- Route `/api/process` through the queue instead of calling `pool_alloc` directly (Ali + Manan)
- `REQ_STOP` poison pill and ordered shutdown (Ali)
- Emit `REQUEST_CREATED`, `QUEUE_PUT`, `QUEUE_GET`, `SEM_WAIT_BLOCKED`, `SEM_POST` (Ali)
- `pace()` with play/step/fast, `/api/mode`, `/api/speed`, `/api/step` (Manan + Ali)

**Step 2: UI scenario**
- `ThreadLanes`, `QueueView`, `SemaphorePanel` components (Ali)
- L6 page: five producers, one consumer, blocked lanes, counters (Ali)
- `PlaybackControls`: Play, Pause, Step, Speed (Manan)

**Step 3: Testing**
- S-07: no request lost, duplicated or handled twice (count and id check)
- Capacity edge cases: capacity 1, producers far outnumbering capacity
- S-10: clean shutdown under load, Valgrind zero leaks, all threads joined
- Helgrind and TSan: zero reports (safe mode), 100 repeated runs
- Step mode advances exactly one event per click
- Animation checklist for L6

**Exit criteria:** S-07 and S-10 pass 100 consecutive runs under TSan. L6 shows semaphore counters and blocked lanes consistent with the real events.

---

### Phase 6: F6 Mutex Locks and Race Demonstration (L7) · ~1 week

**Feature:** pool mutex everywhere, unsafe mode, race detection, compaction under exclusive access.
**Scenarios:** S-08, S-09.
**Lead:** Ali Hussnain.

**Step 1: Backend**
- Audit that every pool access is under `pool->lock` (R-C10) (Ali, reviewed by all)
- `unsafe_mode` flag: skips the lock and inserts a short delay between check and write (Ali)
- Validator: detect overlaps and `used + free ≠ total`, emit `RACE_DETECTED` (Ali + Hanan)
- Compaction exclusivity: queued requests wait during compaction (Saif + Ali)
- Emit `MUTEX_LOCK`, `MUTEX_WAIT`, `MUTEX_UNLOCK` (Ali)
- Endpoint `/api/unsafe`, scenario preset L7 (Manan)

**Step 2: UI scenario**
- `MutexIcon` (padlock, holder, waiters) (Ali)
- L7 page: split screen unsafe vs safe, overlap shake, banner, consistency check indicator (Ali)

**Step 3: Testing**
- S-08: unsafe produces `RACE_DETECTED` reliably (≥ 95% of runs); safe never does (100 of 100 runs)
- S-09: compaction with queued requests, final table consistent
- TSan and Helgrind on safe mode: zero reports (never on unsafe)
- Lock-order review checklist (R-C11, R-C12)
- Animation checklist for L7

**Exit criteria:** S-08 and S-09 pass. Race demonstration is reliable enough to show live.

---

### Phase 7: F7 Integration, Policy Comparison and Full Demo (L8, Compare) · ~1.5 weeks

**Feature:** seeded workload generator, policy comparison, guided full demo.
**Scenarios:** S-13, S-15 (plus a regression run of S-01 to S-14).
**Lead:** All, coordinated by Abdul Manan.

**Step 1: Backend**
- Seeded workload generator (size distribution, arrival pattern, hold times) (Hanan)
- `/api/compare`: run the same workload under all three policies in Fast mode and return measured metrics (Hanan + Manan)
- Scripted demo runner for S-15 steps with captions (Manan)
- CLI fallback (`--cli`) able to run the whole demo without the web UI (Manan)

**Step 2: UI scenario**
- Compare page with Recharts bar charts (Manan)
- L8 guided demo with step captions in `ExplainPanel` (Manan, all review)
- Lesson picker menu polished (Manan)

**Step 3: Testing**
- S-13: identical results for identical seeds, results measured not hard-coded
- S-15: full demo under 6 minutes with no manual fixes, run three times
- Full regression of S-01 to S-14
- Valgrind, TSan, ASan on the full run
- Cross-browser check (Chrome, Firefox), projector resolution check

**Exit criteria:** every scenario passes, the full demo is rehearsed and repeatable, the CLI fallback works.

---

### Phase 8: Polish, Documentation and Submission · ~1 week

| Task | Owner |
|---|---|
| Predict-first prompts and explanation text for all lessons (plain language) | Each lesson's owner |
| Reduce-motion setting, accessibility pass (labels with colour) | Manan |
| Fix proposal issues: duplicate roll number, project name | All |
| README (what it is, how to run, screenshots) | Manan |
| Final report mapping each OS concept to the code and lesson | All |
| Demo rehearsal with timing, backup plan (CLI) | All |
| Tag release, verify clean clone builds on a fresh Ubuntu machine | Ali |

**Exit criteria:** acceptance criteria in `PRD.md` section 10 all met.

## 5. Priorities if time runs short

Cut from the bottom, never from the top:

| Priority | Content |
|---|---|
| **Must** | Phases 0 to 6: F1 allocation, F2 coalescing, F3 stats and processes, F4 compaction, F5 queue and semaphores, F6 mutex and race demo (these cover every concept named in the proposal) |
| **Should** | Phase 7: policy comparison and guided demo, CLI fallback |
| **Could** | Predict-first prompts everywhere, CSV export, reduce-motion setting, extra presets |

The CLI fallback should be treated as **Should**, but it protects the demo if the web UI has problems, so do it before cosmetic work.

## 6. Timeline summary

| Phase | Feature | Lesson | Lead | Weeks |
|---|---|---|---|---|
| 0 | Foundation | none | Manan | 1 |
| 1 | F1 Allocation | L1, L2 | Hanan | 1.5 |
| 2 | F2 Coalescing | L3 | Saif | 1 |
| 3 | F3 Processes and stats | L4 | Manan | 1 |
| 4 | F4 Compaction | L5 | Saif | 1 |
| 5 | F5 Queue and semaphores | L6 | Ali | 1.5 |
| 6 | F6 Mutex and race demo | L7 | Ali | 1 |
| 7 | F7 Integration and demo | L8, Compare | All | 1.5 |
| 8 | Polish and submission | none | All | 1 |
| | **Total** | | | **~10.5** |

If the deadline is shorter, run the next feature's backend in parallel with the current feature's testing (different owners), but never start a feature's UI before its backend emits real events or its mock file is agreed.

## 7. Parallel work allowed without breaking the order

The order within a feature is fixed, but different people can overlap across features:

- While feature *N* is in **testing**, its backend owner can begin feature *N+1* **backend**.
- UI work for feature *N+1* can start against **mock events** while its backend is being written, but is not marked done until it passes on the live backend.
- Nobody merges feature *N+1* to `main` before feature *N* is Done.

## 8. Status tracker

Update this table in every PR.

| Phase | Backend | UI | Testing | Done |
|---|---|---|---|---|
| 0 Foundation | ☑ | ☑ | ☑ | ☑ |
| 1 F1 Allocation (L1, L2) | ☑ | ☑ | ☑ | ☑ |
| 2 F2 Coalescing (L3) | ☑ | ☑ | ☑ | ☑ |
| 3 F3 Processes and stats (L4) | ☐ | ☐ | ☐ | ☐ |
| 4 F4 Compaction (L5) | ☐ | ☐ | ☐ | ☐ |
| 5 F5 Queue and semaphores (L6) | ☐ | ☐ | ☐ | ☐ |
| 6 F6 Mutex and race demo (L7) | ☐ | ☐ | ☐ | ☐ |
| 7 F7 Integration and demo (L8, Compare) | ☐ | ☐ | ☐ | ☐ |
| 8 Polish and submission | ☐ | ☐ | ☐ | ☐ |

## 9. Risks specific to the plan

| Risk | Mitigation |
|---|---|
| Phase 5 and 6 (concurrency) take longer than planned | Start the queue design early in Phase 1 as a paper design. Keep Ali's TSan tooling ready from Phase 0 |
| One person is a bottleneck for the frontend shell | Shared components are built in Phase 0, and each lesson owner builds their own lesson page |
| Frontend/backend drift | Contract freeze in Phase 0, mock files recorded from real backend after each feature |
| Demo day failure | CLI fallback, rehearsed demo, tagged release verified on a clean machine |
| Scope creep (extra visuals) | Anything not tied to an S-xx scenario or FR requirement waits until after Phase 7 |
