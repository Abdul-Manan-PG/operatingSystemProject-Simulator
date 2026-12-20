# scenario.md: Functional Scenarios

All scenarios for the Memory Allocation & Synchronization Simulator. Each scenario has a **Setup**, **Actions**, **Expected result** and the requirement IDs it covers (see `PRD.md`). Sizes are in KB. Address ranges are inclusive.

These scenarios double as **acceptance tests**. Each has an ID (`S-xx`) that the test suite, the lessons (`animation.md`) and the phases (`plan.md`) refer to.

| Group | Scenarios | Lesson |
|---|---|---|
| A. Allocation | S-01 to S-03 | L1, L2, L4 |
| B. Reclamation | S-04 to S-06 | L3, L5 |
| C. Concurrency | S-07 to S-10 | L6, L7 |
| D. Process management and monitoring | S-11 to S-13 | Sandbox, Compare |
| E. Edge cases | S-14 | Tests |
| F. End-to-end demo | S-15 | L8 |

---

## A. Allocation

### S-01: Initialize the memory pool
- **Setup:** Start with pool size 1000.
- **Action:** Open the memory map and statistics.
- **Expected:**
  - One free block `0–999`.
  - Used = 0, Free = 1000, free blocks = 1, external fragmentation = 0%.
  - No active PIDs.
- **Covers:** FR-1, FR-2, FR-3, FR-21

### S-02: Same request under First, Best and Worst Fit
- **Setup:** 1930 KB pool:

| Block | Range | Size | Status |
|---|---|---|---|
| Hole A | 0–99 | 100 | Free |
| P1 | 100–149 | 50 | Used |
| Hole B | 150–649 | 500 | Free |
| P2 | 650–729 | 80 | Used |
| Hole C | 730–929 | 200 | Free |
| P3 | 930–989 | 60 | Used |
| Hole D | 990–1289 | 300 | Free |
| P4 | 1290–1329 | 40 | Used |
| Hole E | 1330–1929 | 600 | Free |

- **Action:** P5 requests 212, once per policy from the same starting state.
- **Expected:**

| Policy | Hole chosen | P5 placed at | Remaining fragment |
|---|---|---|---|
| First Fit | B (first that fits) | 150–361 | 288 at 362–649 |
| Best Fit | D (smallest that fits) | 990–1201 | 88 at 1202–1289 |
| Worst Fit | E (largest) | 1330–1541 | 388 at 1542–1929 |

- **Covers:** FR-4, FR-5

### S-03: Allocation fails because of fragmentation
- **Setup:** 1000 KB pool with four free holes of 150 each (600 free total), separated by used blocks.
- **Action:** P9 requests 300.
- **Expected:**
  - Request fails with reason `FRAGMENTED`: "Total free 600 ≥ 300 but largest block is 150".
  - External fragmentation = 75% (1 − 150/600).
  - Failure counter +1.
  - Compaction is suggested, or triggered automatically if auto-compaction is on.
- **Covers:** FR-6, FR-10, FR-22, FR-24

---

## B. Reclamation

### S-04: Coalescing on termination
- **Setup:** 1000 KB pool: P1 `0–99`, P2 `100–199`, P3 `200–299`, free `300–999` (700).
- **Actions and expected results:**
  1. Terminate P2 → 100 KB hole at `100–199`. No merge (neighbours are used).
  2. Terminate P1 → merges right: one free block `0–199` (200).
  3. Terminate P3 → merges both sides: one free block `0–999` (1000).
- **Invariant:** after every step no two adjacent blocks are both free.
- **Covers:** FR-8, FR-9

### S-05: Compaction
- **Setup:** 600 KB pool:

| Before | Range | Size |
|---|---|---|
| P1 | 0–99 | 100 |
| Free | 100–149 | 50 |
| P2 | 150–229 | 80 |
| Free | 230–299 | 70 |
| P3 | 300–359 | 60 |
| Free | 360–599 | 240 |

  External fragmentation before: 33.3% (1 − 240/360).
- **Action:** Run compaction.
- **Expected:**

| After | Range | Size |
|---|---|---|
| P1 | 0–99 | 100 (not moved) |
| P2 | 100–179 | 80 (moved) |
| P3 | 180–239 | 60 (moved) |
| Free | 240–599 | 360 |

  - Fragmentation = 0%, compaction counter +1.
  - Log: "2 blocks relocated".
  - Process base addresses updated.
- **Covers:** FR-10, FR-11, FR-24

### S-06: Fail, compact, retry
- **Setup:** State of S-03 with auto-compaction on.
- **Action:** P9 requests 300.
- **Expected:**
  1. First attempt fails (`FRAGMENTED`).
  2. System compacts → one 600 KB free block.
  3. Request is retried and succeeds.
  4. Log shows all three events in order.
- **Covers:** FR-6, FR-10, FR-11

---

## C. Concurrency and synchronization

### S-07: Producer-consumer queue under load
- **Setup:** Queue capacity 3, five process threads (producers), one allocator thread (consumer).
- **Action:** All five threads submit requests at nearly the same time.
- **Expected:**
  - After 3 queued requests the next producers block on the `empty` semaphore.
  - The allocator blocks on the `full` semaphore when the queue is empty.
  - No request is lost, duplicated or handled twice.
  - All five outcomes appear in the log.
- **Covers:** FR-15, FR-17, FR-18

### S-08: Race condition demo (mutex off vs on)
- **Setup:** Debug flag disables the partition-table mutex (**unsafe mode**) and inserts a short delay between "check hole is free" and "mark it used".
- **Action:** Run 8 threads × 1000 iterations, once unsafe and once safe.
- **Expected:**
  - **Unsafe:** validator detects overlapping blocks or `used + free ≠ total`, and emits `RACE_DETECTED`.
  - **Safe:** zero violations in 100 consecutive runs.
- **Covers:** FR-7, FR-16, FR-30, NFR-2

### S-09: Compaction while requests are arriving
- **Setup:** Fragmented pool, several requests queued, compaction starts.
- **Action:** Allocator takes exclusive access and compacts.
- **Expected:**
  - No allocation or free runs during compaction.
  - New requests wait in the queue and are served afterwards.
  - Final table is consistent: no overlaps, `used + free = total`.
- **Covers:** FR-19

### S-10: Clean shutdown
- **Action:** Quit while threads are running or blocked on the queue.
- **Expected:**
  - Blocked threads are woken (poison pill) and exit.
  - All threads are joined.
  - Mutexes and semaphores destroyed; Valgrind reports zero leaks.
- **Covers:** FR-20, NFR-10

---

## D. Process management and monitoring

### S-11: Process lifecycle by PID
- **Actions:**
  1. Create PIDs 101, 102, 103 with different sizes.
  2. List processes.
  3. Terminate PID 102.
  4. Try to terminate PID 999.
- **Expected:**
  - List shows PID, size, state and block range.
  - Terminating 102 frees its block, which coalesces with free neighbours.
  - PID 999 returns "No such process" (HTTP 404) and changes nothing.
- **Covers:** FR-12, FR-13, FR-14

### S-12: Live statistics and event log
- **Action:** Run a mixed workload and watch the display.
- **Expected:**
  - Memory map shows ranges, PIDs and proportional widths.
  - Statistics always satisfy `used + free = total`.
  - Log lists allocations, frees, merges, compactions and failures in order.
- **Covers:** FR-21, FR-24, FR-26, FR-27

### S-13: Policy comparison
- **Setup:** Fixed seed (e.g. 42), 50 requests sized 20–200.
- **Action:** Run the same workload under each policy.
- **Expected:** a result table with measured values (never hand-entered):

| Policy | Failures | Peak ext. fragmentation | Compactions | Avg alloc time |
|---|---|---|---|---|
| First Fit | measured | measured | measured | measured |
| Best Fit | measured | measured | measured | measured |
| Worst Fit | measured | measured | measured | measured |

  Re-running with the same seed gives identical results.
- **Covers:** FR-4, FR-25, NFR-3

---

## E. Edge cases

### S-14: Invalid and boundary requests

| Input | Expected behaviour |
|---|---|
| Size 0 or negative | Rejected: validation error (HTTP 400) |
| Size greater than pool | Rejected: "exceeds total memory" |
| Size exactly equal to a hole | Hole fully consumed; no zero-size leftover block |
| Pool completely full | Fails with reason `INSUFFICIENT`, not `FRAGMENTED` |
| Free same PID twice | Second free ignored with a warning (no double free) |
| Duplicate PID on create | Rejected: "PID already exists" |
| Non-numeric input in CLI | Re-prompt, no crash |
| Policy switch mid-run | Applies to the next request only; existing blocks unchanged |

- **Covers:** FR-5, FR-6, FR-7, FR-8, NFR-7

---

## F. End-to-end demo

### S-15: Full demonstration (≈5 minutes)

| Step | Action | What the audience sees | Scenario |
|---|---|---|---|
| 1 | Initialize 1000 KB pool | One free block | S-01 |
| 2 | Launch 6 process threads with varied sizes under First Fit | Concurrent requests through the queue | S-07 |
| 3 | Show live map and statistics | Blocks, PIDs, rising fragmentation | S-12 |
| 4 | Repeat under Best Fit, then Worst Fit | Different placements | S-02, S-13 |
| 5 | Run mutex-off, then mutex-on | Race detected, then prevented | S-08 |
| 6 | Terminate selected processes | Automatic coalescing | S-04 |
| 7 | Request a block that fails from fragmentation | Failure message | S-03 |
| 8 | Run compaction | One consolidated free block | S-05, S-06 |
| 9 | Show final statistics and policy comparison | Wrap-up | S-13 |

- **Expected:** completes in under 6 minutes with no manual intervention beyond the scripted clicks.

---

## Traceability

| Module (owner) | Scenarios |
|---|---|
| Allocation (Abdul Hanan) | S-01, S-02, S-03, S-13, S-14 |
| Concurrency (Ali Hussnain) | S-07, S-08, S-09, S-10 |
| Reclamation (Saif ur Rehman) | S-04, S-05, S-06, S-09 |
| Monitoring and UI (Abdul Manan) | S-11, S-12, S-13, S-15 |

**Integration scenarios** (need several members' modules): S-06, S-09, S-13, S-15. These get the most attention in testing.

## Using these as tests

- Each scenario with exact numbers (S-01 to S-06, S-11, S-14) becomes a deterministic unit or API test with those numbers hard-coded.
- Concurrency scenarios (S-07 to S-10) become stress tests run under Helgrind or TSan, repeated many times.
- S-13 and S-15 are run manually and by script and compared against recorded baselines.
