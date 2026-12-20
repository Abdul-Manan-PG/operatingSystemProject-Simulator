# animation.md: Animation Design and Implementation

How every scenario in `scenario.md` is animated in the React UI. Core principle: **the backend emits events, the frontend plays them.** The animation is never a guess. It shows what the real threads and real data structures did.

---

## 1. Principles

1. **Event-driven.** Every meaningful backend step emits an event. The UI turns each event into an animation.
2. **Truthful ordering.** Pacing (slow-motion, step mode) happens in the backend, so semaphore waits and lock acquisitions appear in their true order.
3. **Same layout everywhere.** Every lesson uses the same screen structure, so there is nothing new to learn about the interface itself.
4. **Predict, watch, explain.** Each lesson asks the user to predict first, then plays, then shows a takeaway.
5. **State is never lost.** Decorative animations can be skipped when the UI lags. State-changing animations cannot. A periodic snapshot resync corrects any drift.

## 2. Screen layout (all lessons)

```
┌───────────────┬────────────────────────────┬────────────┐
│ ExplainPanel  │  Main visual (MemoryBar,   │ StatsPanel │
│ (objective,   │  ThreadLanes, QueueView)   │            │
│  step text,   │                            │ EventLog   │
│  takeaway)    │                            │            │
├───────────────┴────────────────────────────┴────────────┤
│ ▶ Play  ⏸ Pause  ⏭ Step  ⏪ Reset   Speed ──●──  Policy ▾ │
└─────────────────────────────────────────────────────────┘
```

## 3. Playback modes (backend `pace()`)

After each event the backend calls `pace()`:

| Mode | Behaviour | Used for |
|---|---|---|
| **Play** | Sleeps `speed_ms` (set by slider) | Normal lessons |
| **Step** | Waits on a step semaphore until the user clicks Next | Studying one decision at a time |
| **Fast** | No-op | Compare page, stress tests |

API: `POST /api/speed {ms}`, `POST /api/mode {mode}`, `POST /api/step`.

## 4. Event catalogue

Event envelope:

```json
{ "seq": 42, "t": 1734700000123, "type": "FIT_SCAN", "pid": 105,
  "data": { "blockId": 7, "start": 150, "size": 500, "fits": true } }
```

| Event | Emitted by | `data` fields | Kind |
|---|---|---|---|
| `REQUEST_CREATED` | threads.c | `pid, size` | state |
| `QUEUE_PUT` | queue.c | `pid, depth, empty, full` | state |
| `QUEUE_GET` | queue.c | `pid, depth, empty, full` | state |
| `SEM_WAIT_BLOCKED` | queue.c | `thread, sem` (`empty`/`full`) | state |
| `SEM_POST` | queue.c | `thread, sem, value` | state |
| `MUTEX_LOCK` | memory.c | `thread` | state |
| `MUTEX_WAIT` | memory.c | `thread, holder` | state |
| `MUTEX_UNLOCK` | memory.c | `thread` | state |
| `FIT_SCAN` | alloc.c | `blockId, start, size, fits` | decorative |
| `FIT_CHOSEN` | alloc.c | `blockId, policy` | state |
| `BLOCK_SPLIT` | memory.c | `blockId, usedId, remainderId, pid, usedSize, remSize` | state |
| `ALLOC_FAILED` | alloc.c | `pid, size, reason` (`FRAGMENTED`/`INSUFFICIENT`), `totalFree, largest` | state |
| `BLOCK_FREED` | free.c | `blockId, pid` | state |
| `BLOCK_MERGED` | free.c | `keptId, removedIds[], newSize, side` | state |
| `COMPACT_START` | free.c | `blocksToMove` | state |
| `BLOCK_MOVED` | free.c | `blockId, from, to` | state |
| `COMPACT_END` | free.c | `freeStart, freeSize` | state |
| `RACE_DETECTED` | validator | `kind` (`OVERLAP`/`TOTAL_MISMATCH`), `blockIds` | state |
| `STATS_UPDATED` | stats.c | full stats object | state |

*Kind*: **state** events must always be applied. **decorative** events can be skipped under lag.

Rules for event emission are in `rules.md` (section E).

## 5. Frontend architecture

```
useSimulator()  ── WebSocket ──►  eventQueue
                                      │
                               EventPlayer  (one event at a time)
                                      │
                      animations[event.type](event, ctx)
                                      │
                           visualState (Zustand store)
                                      │
                  MemoryBar / ThreadLanes / QueueView / StatsPanel
```

### 5.1 Visual state

```ts
type VBlock = {
  id: number;            // stable key. Never reuse
  start: number;
  size: number;
  state: "FREE" | "USED";
  pid: number;           // 0 if free
  fx?: "scan-ok" | "scan-no" | "chosen" | "moving" | "race";  // transient effect
};

type VisualState = {
  total: number;
  blocks: VBlock[];
  queue: { cap: number; items: number[]; empty: number; full: number };
  threads: Record<string, "running" | "blocked-empty" | "blocked-full" | "blocked-mutex" | "idle">;
  mutexHolder: string | null;
  stats: Stats;
  banner?: string;       // e.g. "Compaction: allocation paused"
};
```

### 5.2 EventPlayer

```ts
const animations: Record<EventType, (e: Event, ctx: Ctx) => Promise<void>> = {
  FIT_SCAN:     async (e, ctx) => { ctx.setFx(e.data.blockId, e.data.fits ? "scan-ok" : "scan-no"); await ctx.wait(1); },
  BLOCK_SPLIT:  async (e, ctx) => { ctx.splitBlock(e.data); await ctx.wait(1); },
  BLOCK_MERGED: async (e, ctx) => { ctx.mergeBlocks(e.data); await ctx.wait(1); },
  // one function per event type
};

async function play(e: Event) {
  if (mode === "fast" && e.kind === "decorative") return;   // skip
  await animations[e.type](e, ctx);
}
```

`ctx.wait(n)` sleeps `n × speedFactor`, or resolves immediately in Fast mode or with reduce-motion on.

### 5.3 Libraries

| Need | Library |
|---|---|
| Block width, position, split and merge | **Framer Motion** (`layout` prop, `AnimatePresence`) |
| Thread lanes, semaphores, tokens | SVG + Framer Motion |
| Charts (Compare page) | Recharts |
| State | Zustand |

### 5.4 Animation recipes by concept

| Concept | Technique |
|---|---|
| Split | Shrink the original block's width, insert the remainder with a scale-in |
| Merge | Fade borders between neighbours to 0, animate width to the sum, remove extras, show label "100 + 50 + 70 = 220" |
| Compaction move | Animate each block's x to its new start, count the address label down |
| Scan cursor | One absolutely positioned marker moves block to block (green = fits, red = too small) |
| Semaphore | Numeric badge animates its value, flashes at 0 |
| Blocked thread | Lane colour changes, pulsing "sleeping on `empty`/`full`/mutex" label until the matching `SEM_POST` / `MUTEX_UNLOCK` |
| Mutex | Padlock icon next to the holder thread; waiting threads show "waiting for mutex" |
| Race overlap | Two blocks drawn at overlapping positions with red outline and a shake, plus `RACE_DETECTED` banner |
| Failed request | Request token bounces back with a shake, message explains the reason |
| Fragmentation gauge | Arc or bar animates to the new percentage |

Use **stable block ids** as React keys. Otherwise splits and moves will jump instead of animate.

## 6. Lessons

Each lesson: objective, setup, user action, animation sequence, takeaway, scenarios covered, events used.

### L1: Memory pool and allocation (splitting)
- **Objective:** see how memory is tracked and carved up.
- **Setup:** empty 1000 KB pool.
- **User action:** click **New process**, enter a size.
- **Animation:**
  1. A request token appears and flies toward the bar (`REQUEST_CREATED`).
  2. The chosen free hole highlights (`FIT_CHOSEN`).
  3. The hole splits with a cut line: the left part takes the process colour and PID, the remainder stays grey (`BLOCK_SPLIT`).
  4. Stats counters tick up (`STATS_UPDATED`).
- **Takeaway:** "A free block was split into the part we need and a leftover hole."
- **Scenarios:** S-01, S-11. **Events:** `REQUEST_CREATED, FIT_CHOSEN, BLOCK_SPLIT, STATS_UPDATED`

### L2: First, Best and Worst Fit
- **Objective:** the same request lands in different places.
- **Setup:** the 1930 KB pool from S-02, shown as **three stacked bars**, one per policy.
- **User action:** predict the placement, then request 212 KB.
- **Animation:**
  1. A scan cursor moves hole by hole in all three bars at once (`FIT_SCAN`).
  2. Too-small holes flash red "too small". Fitting holes flash green with their size.
  3. First Fit stops at the first green hole. Best and Worst keep scanning, outlining the current best or largest.
  4. The winners pulse (`FIT_CHOSEN`), the block drops in and splits (`BLOCK_SPLIT`).
  5. A comparison strip shows leftover fragments (288, 88, 388).
- **Takeaway:** each policy trades scan time against leftover fragment size.
- **Scenarios:** S-02. **Events:** `FIT_SCAN, FIT_CHOSEN, BLOCK_SPLIT`

### L3: Deallocation and coalescing
- **Objective:** freed neighbours merge.
- **Setup:** S-04 state. Four preset buttons load: no free neighbour, left free, right free, both free.
- **User action:** click a process, then **Terminate**.
- **Animation:**
  1. The block fades to grey (`BLOCK_FREED`).
  2. Borders between adjacent free blocks dissolve.
  3. Widths merge into one with the label "100 + 50 + 70 = 220" (`BLOCK_MERGED`).
- **Takeaway:** coalescing stops tiny useless holes from piling up.
- **Scenarios:** S-04. **Events:** `BLOCK_FREED, BLOCK_MERGED, STATS_UPDATED`

### L4: External fragmentation and a failed request
- **Objective:** enough total free memory is not enough.
- **Setup:** four 150 KB holes (S-03).
- **User action:** request 300 KB.
- **Animation:**
  1. The scan checks each hole and every one flashes red (`FIT_SCAN`).
  2. A bracket sums the holes ("Total free: 600") while a second marker shows "Largest: 150".
  3. The request token bounces back with a shake: "Fragmented, not out of memory" (`ALLOC_FAILED`).
  4. The fragmentation gauge fills to 75%.
- **Takeaway:** this is why compaction exists.
- **Scenarios:** S-03. **Events:** `FIT_SCAN, ALLOC_FAILED, STATS_UPDATED`

### L5: Compaction
- **Objective:** consolidate free space.
- **Setup:** S-05 state, optionally followed by the failed request from L4 (S-06).
- **User action:** click **Compact**.
- **Animation:**
  1. Banner: "Compaction: allocation paused" (`COMPACT_START`).
  2. Each used block slides left in turn with its address label counting down (`BLOCK_MOVED`).
  3. Free holes merge into one growing block on the right (`COMPACT_END`).
  4. The fragmentation gauge falls to 0%.
  5. If launched from L4, the failed request retries and succeeds.
- **Takeaway:** compaction costs work (blocks must be moved) but restores large free space.
- **Scenarios:** S-05, S-06, S-09. **Events:** `COMPACT_START, BLOCK_MOVED, COMPACT_END, FIT_CHOSEN, BLOCK_SPLIT`

### L6: Producer-consumer queue and semaphores
- **Objective:** semaphores coordinate threads.
- **Setup:** queue capacity 3, five producer threads, one allocator thread (S-07).
- **User action:** **Launch 5 processes**, or step manually.
- **Animation:**
  1. `ThreadLanes` shows five producer lanes and one consumer lane.
  2. Requests drop into queue slots (`QUEUE_PUT`). The `empty` badge falls, `full` rises.
  3. When all slots are full the next producer lane turns amber: "sleeping on `empty`" (`SEM_WAIT_BLOCKED`).
  4. The consumer takes an item (`QUEUE_GET`), `empty` increments (`SEM_POST`), and the sleeping producer wakes and drops its request.
  5. With an empty queue the consumer lane shows "sleeping on `full`".
- **Takeaway:** semaphores count available slots and items, and blocked threads wait without busy-looping.
- **Scenarios:** S-07, S-10. **Events:** `REQUEST_CREATED, QUEUE_PUT, QUEUE_GET, SEM_WAIT_BLOCKED, SEM_POST`

### L7: Race condition versus mutex
- **Objective:** why locks are needed.
- **Layout:** split screen: **Unsafe (no mutex)** on the left, **Safe (mutex)** on the right.
- **Setup:** two threads request memory at the same moment, same free hole (S-08).
- **Animation, unsafe:**
  1. Both threads read the hole as free and glow.
  2. Both write, and two blocks overlap on the bar.
  3. The overlap flashes red, banner `RACE_DETECTED`, and the check `used + free = total` fails.
- **Animation, safe:**
  1. Thread A takes the lock (padlock icon, `MUTEX_LOCK`).
  2. Thread B shows "waiting for mutex" (`MUTEX_WAIT`).
  3. A unlocks (`MUTEX_UNLOCK`), B proceeds and gets the next hole.
  4. Consistency check passes.
- **Takeaway:** the mutex serialises the critical section.
- **Scenarios:** S-08. **Events:** `MUTEX_LOCK, MUTEX_WAIT, MUTEX_UNLOCK, RACE_DETECTED, BLOCK_SPLIT`

### L8: Full integration demo
- **Objective:** everything together.
- **User action:** **Run full demo**, or build a custom run.
- **Animation:** the S-15 script in order, with captions in the `ExplainPanel` for each step.
- **Scenarios:** S-15 (all). **Events:** all.

### Sandbox page
Free play: create and terminate processes, switch policy, toggle Play/Step/Fast, trigger compaction, toggle unsafe mode. Same layout as lessons, no captions.

### Compare page
Run the same seeded workload under all three policies in Fast mode. No animation. Recharts bar charts for failures, peak fragmentation, compactions and time (S-13).

## 7. Robustness

- **Sequence numbers:** the client detects gaps and reorders out-of-order events using `seq`.
- **Drop-safe:** under lag, skip *decorative* events, never *state* events.
- **Resync:** every ~2 s and after any skip, fetch `/api/snapshot` and correct the visual state to match.
- **Reconnect:** on WebSocket loss, show "reconnecting", then resync from snapshot.
- **Reduce motion:** setting turns all animations into instant state changes (FR-34).
- **Performance:** animate only `transform` and `opacity` where possible. Cap visible log entries (e.g. 200).

## 8. Backend additions required for animation

1. `events.c`: bounded event buffer under its own mutex, with a `seq` counter and `emit_event(type, json)`.
2. `pace()`: sleep or step-semaphore hook, controlled by `/api/speed`, `/api/mode`, `/api/step`.
3. Unsafe mode flag (L7): disables the pool mutex and adds a short delay between check and write so the race is reproducible.
4. Scenario presets: `POST /api/scenario/{L1..L8}` loads the exact starting state a lesson needs.
5. Validator: checks overlap and `used + free = total` after each mutation and emits `RACE_DETECTED`.

## 9. Mock events (frontend without backend)

Each lesson has `frontend/mocks/Lx.events.json`:

```json
{
  "lesson": "L1",
  "initial": { "total": 1000, "blocks": [{ "id": 1, "start": 0, "size": 1000, "state": "FREE", "pid": 0 }] },
  "events": [
    { "seq": 1, "type": "REQUEST_CREATED", "pid": 101, "data": { "pid": 101, "size": 100 } },
    { "seq": 2, "type": "FIT_CHOSEN",      "pid": 101, "data": { "blockId": 1, "policy": "FIRST_FIT" } },
    { "seq": 3, "type": "BLOCK_SPLIT",     "pid": 101, "data": { "blockId": 1, "usedId": 2, "remainderId": 3, "pid": 101, "usedSize": 100, "remSize": 900 } }
  ]
}
```

These files are written by hand from `scenario.md` in Phase 0. Later they are replaced by recordings of the real backend and kept as regression fixtures.

## 10. Animation acceptance checklist

For every lesson:

- [ ] Every event type listed for the lesson has an animation.
- [ ] Final visual state equals `/api/snapshot` after the run.
- [ ] Step mode advances exactly one event per click.
- [ ] Fast mode produces the same final state as Play mode.
- [ ] Reduce-motion produces the same final state with no motion.
- [ ] Reset returns to the lesson's initial state.
- [ ] Explanation text and takeaway are shown at the right moments.
- [ ] Looks correct on a 1280 px wide screen (projector size) and a laptop.
