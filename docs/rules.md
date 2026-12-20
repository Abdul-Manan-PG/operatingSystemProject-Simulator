# rules.md: Project Rules

Rules every team member (and any AI coding assistant) must follow. Rules have IDs so reviews can cite them ("violates R-C3"). If a rule must be broken, discuss it with the team first and record the exception in the pull request.

---

## 1. General rules (R-G)

| ID | Rule |
|---|---|
| R-G1 | Read `context.md` before changing anything. The contracts there (`memsim.h`, snapshot JSON, event schema, REST API) are frozen after Phase 0. Changing a contract needs all four members' agreement and an update to `context.md` and `animation.md` in the same pull request. |
| R-G2 | Every feature is delivered in this order: **backend, then UI scenario, then testing**, before the next feature starts (see `plan.md`). |
| R-G3 | Every change traces to a requirement (FR/NFR) or a scenario (S-xx). No untraceable features. |
| R-G4 | Own your module. Do not edit another member's file without telling them. Ask for a change or open a PR for review. |
| R-G5 | The simulated pool is metadata. Never use real `malloc` regions as the memory pool. |
| R-G6 | Keep it simple. Prefer the obvious implementation over a clever one. This is a teaching tool. |
| R-G7 | No dead code, commented-out blocks or TODOs without an owner and a ticket in the PR description. |

## 2. C coding rules (R-C)

### Style and safety

| ID | Rule |
|---|---|
| R-C1 | C11, compile with `-Wall -Wextra -Wpedantic -pthread`. Zero warnings. |
| R-C2 | Every `malloc` is checked, and every allocated object has one clear owner and one matching `free`. |
| R-C3 | Never use `strcpy`, `sprintf`, `gets`. Use `snprintf`, `strncpy` with explicit termination, bounds-checked copies. |
| R-C4 | Validate all external input (API bodies, CLI input) at the boundary: type, range, existence. Reject with a clear error. |
| R-C5 | Functions do one thing and are under ~50 lines where practical. Use meaningful names (`pool_alloc`, not `pa`). |
| R-C6 | Public functions are declared in `memsim.h` with a short comment on contract (inputs, outputs, locking expectations). Internal helpers are `static`. |
| R-C7 | No global mutable state except the single `MemoryPool`, `RequestQueue` and event bus created in `main.c` and passed by pointer. |
| R-C8 | Check return values of `pthread_*`, `sem_*` and socket calls. |

### Concurrency (the most important section)

| ID | Rule |
|---|---|
| R-C10 | **All access** to the partition list and statistics happens while holding `pool->lock`. The only exception is unsafe mode (lesson L7), which is gated by `pool->unsafe_mode`. |
| R-C11 | **Lock order is fixed:** queue mutex, then pool mutex. Never take them in the opposite order. Never hold both longer than needed. |
| R-C12 | **Never call `sem_wait` (or any blocking call) while holding the pool mutex.** This is the classic producer-consumer deadlock. |
| R-C13 | Producers: `sem_wait(empty)` → lock queue mutex → write → unlock → `sem_post(full)`. Consumer: mirror image. Do not reorder. |
| R-C14 | Only the **allocator thread** consumes requests and mutates the pool. Process threads only enqueue. |
| R-C15 | Compaction holds `pool->lock` for its entire duration (FR-19). |
| R-C16 | **Shutdown:** send a `REQ_STOP` poison pill, wake every blocked thread (`sem_post` as needed), then `pthread_join` all threads, then destroy mutexes and semaphores. No detached threads. |
| R-C17 | Snapshots: copy the data under the lock, release the lock, then serialize to JSON. Never hold the pool lock during network I/O or JSON building. |
| R-C18 | Never call `emit_event()` while holding the pool lock if it can block. The event bus uses its own mutex and a non-blocking bounded buffer (drop oldest *decorative* events if full, never state events). |
| R-C19 | `pace()` is called **outside** the pool lock, except where the animation must show the lock being held (L7), where the lock-holding step is paced under a dedicated flag. Document this in code. |
| R-C20 | Unsafe mode is **only** reachable through the explicit toggle. It is never the default, and never enabled during tests other than the race test. |

### Memory algorithm invariants (checked by the validator and unit tests)

| ID | Invariant |
|---|---|
| R-M1 | Blocks are sorted by `start`, contiguous, and non-overlapping. `block[i].start + block[i].size == block[i+1].start`. |
| R-M2 | The first block starts at 0 and the last ends at `total_size`. |
| R-M3 | `used + free == total_size` at all times. |
| R-M4 | No two adjacent blocks are both free (coalescing is complete after every free). |
| R-M5 | No block has size ≤ 0. An exact fit never leaves a zero-size remainder. |
| R-M6 | A used block has `pid > 0`. A free block has `pid == 0`. |
| R-M7 | Block ids are unique and never reused during a run. |
| R-M8 | Tie-breaking is deterministic: Best Fit and Worst Fit choose the lowest start address among equal sizes. |

## 3. Event rules (R-E)

| ID | Rule |
|---|---|
| R-E1 | Every mutation of the pool and every synchronization action emits the matching event from the catalogue in `animation.md`. |
| R-E2 | Events carry a monotonically increasing `seq` assigned under the event bus lock. |
| R-E3 | Events are emitted **in the order the actions truly happen**. Never fake or reorder events for visuals. |
| R-E4 | Each event is classed `state` or `decorative`. State events are never dropped. |
| R-E5 | Adding an event type requires: catalogue entry, backend emit, frontend animation function, mock file update, and a test. All in one PR. |
| R-E6 | Event `data` uses stable block ids, not array indexes. |

## 4. API rules (R-A)

| ID | Rule |
|---|---|
| R-A1 | Handlers only validate and enqueue or call a module function. They never block on allocation. |
| R-A2 | Status codes: 200 ok, 400 bad input, 404 unknown PID or resource, 409 conflict (e.g. duplicate PID). Error body: `{error, code}`. |
| R-A3 | All JSON is built with `cJSON`. Never hand-format JSON with `printf`. |
| R-A4 | Request bodies are size-limited and fields are type-checked. |
| R-A5 | The API is stateless apart from the one simulation. Reset with `/api/init`. |
| R-A6 | Every endpoint is documented in `context.md` before it is merged. |

## 5. Frontend rules (R-F)

| ID | Rule |
|---|---|
| R-F1 | TypeScript strict mode. No `any` except in the event payload decoder, and there it must be validated. |
| R-F2 | The frontend **never computes memory state itself**. It renders events and snapshots from the backend. |
| R-F3 | One component per file. Shared visuals live in `components/shared/`, lessons in `lessons/`. |
| R-F4 | Every lesson uses the common layout (`animation.md` section 2) and the same `PlaybackControls`. |
| R-F5 | Animation functions return Promises and use `ctx.wait()` so Step, Fast and reduce-motion work automatically. |
| R-F6 | Use block `id` as the React key. Never use array index. |
| R-F7 | Animate only `transform` and `opacity` where possible. |
| R-F8 | Every lesson has: objective, predict-first prompt, step captions, takeaway. Plain language, no jargon without a tooltip. |
| R-F9 | Colour is never the only signal. Pair it with a label or icon (red/green plus "too small"/"fits"). |
| R-F10 | The app works in mock mode (`VITE_USE_MOCK=true`) with no backend running. |
| R-F11 | Resync from `/api/snapshot` after reconnect and after any skipped event. |
| R-F12 | Do not mutate Zustand state outside actions. |

## 6. Git and review rules (R-V)

| ID | Rule |
|---|---|
| R-V1 | Branch per feature: `feature/F1-allocation`, `feature/F2-coalescing`, and so on. `main` is always buildable and demo-ready. |
| R-V2 | Small commits with clear messages: `alloc: add best-fit with deterministic tie-break`. |
| R-V3 | Every change reaches `main` through a pull request reviewed by **another member**. Nobody merges their own PR. |
| R-V4 | A PR must state: requirement or scenario IDs covered, how it was tested, and any contract change. |
| R-V5 | A PR may not merge if CI or the local checklist (section 7) fails. |
| R-V6 | Do not commit build outputs, `node_modules`, binaries or editor files. Keep a correct `.gitignore`. |
| R-V7 | Vendored libraries are committed with their version noted in `vendor/VERSIONS.txt`. |

## 7. Testing rules (R-T)

| ID | Rule |
|---|---|
| R-T1 | Every scenario S-xx becomes at least one automated test (unit, API, or script) before the feature counts as done. |
| R-T2 | Scenarios with exact numbers (S-01 to S-06, S-11, S-14) are deterministic tests with the numbers hard-coded from `scenario.md`. |
| R-T3 | The memory invariants R-M1 to R-M7 are asserted after **every** mutation in test builds. |
| R-T4 | Concurrency tests (S-07 to S-10) run under Helgrind and ThreadSanitizer, and are repeated at least 100 times. |
| R-T5 | Safe mode must show zero races in 100 consecutive runs. Unsafe mode must produce a detected race. |
| R-T6 | Workloads use a seeded generator. A failing test must be reproducible from its seed, which is printed on failure. |
| R-T7 | Run Valgrind (leaks), ASan/UBSan (memory errors) before merging any backend PR. |
| R-T8 | Frontend: each lesson's final visual state is compared with `/api/snapshot` after the run (animation checklist in `animation.md` section 10). |
| R-T9 | A bug fix includes a test that fails without the fix. |
| R-T10 | A feature is **Done** only when the Definition of Done (section 8) is met. |

## 8. Definition of Done (per feature)

A feature (F1, F2, ...) is done when all of these are true:

- [ ] Backend implemented, compiles with zero warnings.
- [ ] Backend invariants (R-M) hold under tests.
- [ ] API endpoints added and documented in `context.md`.
- [ ] Events emitted per the catalogue.
- [ ] UI lesson implemented and animates every event it uses.
- [ ] Mock file exists and matches a recording of the real backend.
- [ ] Scenarios for the feature pass as automated tests.
- [ ] Valgrind, Helgrind, TSan, ASan are clean (safe mode).
- [ ] Animation acceptance checklist passes.
- [ ] PR reviewed by another member and merged.
- [ ] `plan.md` status updated.

## 9. Rules for AI coding assistants

If an AI assistant is used on this project:

1. Load `context.md`, `rules.md` and the relevant section of `scenario.md` and `animation.md` before writing code.
2. Never change a frozen contract (R-G1) without being told to.
3. Do not invent endpoints, events or fields. Use only what is in `context.md` and `animation.md`.
4. Respect the lock order and blocking rules (R-C10 to R-C20) in every concurrency change.
5. Produce code and the matching test together.
6. State which requirement or scenario ID each change covers.
7. When unsure, ask. Do not guess about contracts or behaviour.
8. Never mark a feature done without the Definition of Done evidence.

## 10. Prohibited

- Real `malloc` as the simulated pool.
- Frontend-computed allocation results.
- Faked animation timing or reordered events.
- Disabling the mutex outside the explicit unsafe mode.
- Holding the pool lock during blocking calls, I/O or JSON serialization.
- Detached threads.
- Merging without review.
- Changing a frozen contract in a feature PR without sign-off.
