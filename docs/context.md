# context.md: Project Context

Read this first. It gives a new team member (or an AI coding assistant) everything needed to understand what is being built, how it is structured, and which contracts must not be broken.

---

## 1. What this project is

An **OS Lab semester project** at the Department of CS, UET Lahore (New Campus), submitted to Mr. Waleed Tariq.

A **Memory Allocation & Synchronization Simulator** written in **C on Ubuntu Linux**, with a **React web UI** that animates every step. It demonstrates:

- Contiguous allocation: First Fit, Best Fit, Worst Fit
- Deallocation, coalescing, compaction
- POSIX threads, mutex locks, counting semaphores (producer-consumer queue)
- Fragmentation analysis and live statistics

The pool is **simulated metadata** (a table of blocks), not real memory.

## 2. Team and ownership

| Member | Roll no. | Owns |
|---|---|---|
| Abdul Hanan | 2024-CS-642 | `memory.c`, `alloc.c`: pool init, partition tracking, First/Best/Worst Fit |
| Ali Hussnain | 2024-CS-636 | `queue.c`, `threads.c`: pthreads, mutex, semaphores, producer-consumer |
| Saif ur Rehman | 2024-CS-642* | `free.c`: deallocation, coalescing, compaction |
| Abdul Manan | 2024-CS-643 | `process.c`, `stats.c`, `api.c`, `events.c`, frontend |

> The proposal lists `2024-CS-642` for both Hanan and Saif (one with an asterisk). Verify and correct before submission.

## 3. Architecture

```
main.c  (wires everything together)
 ├─ init pool, queue, event bus
 ├─ start allocator thread (consumer)
 └─ start API server (mongoose: REST + WebSocket)
        │
        ├─ api.c        routes → call module functions
        ├─ memory.c     init, partition table, split
        ├─ alloc.c      first/best/worst fit
        ├─ queue.c      bounded queue + semaphores
        ├─ threads.c    process threads, allocator worker
        ├─ free.c       dealloc, coalesce, compact
        ├─ process.c    PID tracking
        ├─ stats.c      fragmentation, counters
        └─ events.c     event bus: every module calls emit_event()

React (Vite + TS)
 ├─ App, Menu / LessonPicker
 ├─ Lessons L1..L8, Sandbox, Compare
 └─ Shared: MemoryBar, ThreadLanes, QueueView, SemaphorePanel,
            MutexIcon, StatsPanel, EventLog, PlaybackControls, ExplainPanel
```

### Data flow

1. UI sends a **command** over REST (`POST /api/process`).
2. `api.c` creates a process thread (a producer) which puts a `Request` into the bounded queue.
3. The allocator thread (consumer) takes the request, locks the pool mutex, runs the fit algorithm, mutates the table.
4. Each step calls `emit_event()`. `pace()` then slows or pauses depending on the playback mode.
5. Events stream to the browser over **WebSocket**. The `EventPlayer` animates them.
6. The browser periodically fetches `/api/snapshot` to resync.

## 4. Technology decisions (settled)

| Area | Decision | Reason |
|---|---|---|
| Backend language | C11, gcc, `-pthread` | Proposal requirement |
| Threads and sync | `pthread_mutex_t`, `sem_t` | Proposal requirement |
| HTTP/WebSocket | `mongoose` (vendored single file) | Small, event-driven, no heavy dependencies |
| JSON | `cJSON` (vendored) | No hand-escaped JSON |
| Frontend | React + Vite + TypeScript (not Next.js) | Single live dashboard, no SSR or SEO needs |
| Animation | Framer Motion + SVG | `layout` prop animates size and position changes |
| Charts | Recharts | Simple bar charts for Compare |
| State | Zustand | Light store for visual state |
| Live transport | WebSocket | Built into mongoose, bidirectional |
| Fallback UI | CLI menu (`--cli`) | Demo-day safety |

## 5. Core data structures (contract: `include/memsim.h`)

```c
typedef enum { BLOCK_FREE, BLOCK_USED } BlockState;
typedef enum { FIRST_FIT, BEST_FIT, WORST_FIT } Policy;

typedef struct Block {
    int id;               // stable, never reused (frontend uses it as a key)
    int start;            // start address in KB
    int size;             // size in KB
    BlockState state;
    int pid;              // 0 if free
    struct Block *next;
    struct Block *prev;
} Block;

typedef struct {
    Block *head;
    int total_size;
    Policy policy;
    pthread_mutex_t lock;     // guards list + stats
    int alloc_ok, alloc_fail, compactions;
    int next_block_id;
    int unsafe_mode;          // L7: disables lock, adds race window
    int auto_compact;         // F4: compact and retry once on FRAGMENTED (S-06)
    char lock_holder[32];     // active mutex holder name for MUTEX_WAIT
    EventBus *events;         // optional event bus (NULL-safe for unit tests, R-C7)
} MemoryPool;

typedef struct {
    int pid;
    int size;
    enum { REQ_ALLOC, REQ_FREE, REQ_STOP } type;   // REQ_STOP = poison pill
} Request;

typedef struct {
    Request buf[QUEUE_CAP];
    int in, out;
    sem_t empty;              // init QUEUE_CAP
    sem_t full;               // init 0
    pthread_mutex_t mutex;    // protects in/out
} RequestQueue;
```

### Public API (module boundaries)

```c
void    pool_init(MemoryPool *p, int size, Policy pol);
void    pool_set_event_bus(MemoryPool *p, EventBus *bus);
int     pool_load_scenario(MemoryPool *p, const char *scenario_id);
int     pool_alloc(MemoryPool *p, int pid, int size, AllocFailReason *reason_out);   // start address, or -1 (reason via out param)
int     pool_free_ex(MemoryPool *p, int pid);           // frees & coalesces; returns blocks freed (0=missing, -1=invalid)
void    pool_free(MemoryPool *p, int pid);              // frees and coalesces
int     pool_compact_ex(MemoryPool *p);                 // returns blocks relocated (>=0), -1 on error
void    pool_compact(MemoryPool *p);
bool    pool_validate_and_emit(const MemoryPool *p);    // emits RACE_DETECTED on violation
int     pool_run_race_demo(MemoryPool *p, int num_threads, int req_size, int unsafe_flag);
void    pool_snapshot(MemoryPool *p, Snapshot *out);    // copy taken under lock

void    queue_init(RequestQueue *q);
int     queue_init_cap(RequestQueue *q, int capacity);
void    queue_set_event_bus(RequestQueue *q, EventBus *bus);
int     queue_reset_cap(RequestQueue *q, int capacity);
void    queue_put(RequestQueue *q, Request r);          // producer
Request queue_get(RequestQueue *q);                     // consumer
void    queue_signal_shutdown(RequestQueue *q);
void    queue_put_stop(RequestQueue *q);                // REQ_STOP poison pill

int     pool_reset(MemoryPool *p, int size, Policy pol); // safe reset under pool->lock
void    threads_reap_finished(SimContext *ctx);
void    threads_wait_idle(SimContext *ctx);

int     proc_add(ProcessTable *pt, int pid, int size);  // 0 ok, -2 duplicate active PID, -1 invalid/full
int     proc_set_running(ProcessTable *pt, int pid, int start);
int     proc_remove(ProcessTable *pt, int pid);
void    proc_table_sync_from_pool(ProcessTable *pt, MemoryPool *p);
void    proc_table_refresh_addresses(ProcessTable *pt, MemoryPool *p);

int     pool_run_compare(unsigned int seed, int n, int pool_size, int auto_compact, CompareResult *out);
int     api_run_cli_demo(SimContext *ctx);

void    emit_event(EventType t, int pid, const char *json_data);
void    pace(void);                                     // play / step / fast
```

## 6. REST and WebSocket contract

| Method | Endpoint | Body | Purpose |
|---|---|---|---|
| POST | `/api/init` | `{size, policy}` | Reset and initialize the pool |
| POST | `/api/process` | `{pid, size, holdMs}` | Create a process thread |
| DELETE | `/api/process/:pid` | | Terminate a process |
| GET | `/api/processes` | | List processes |
| POST | `/api/compact` | `{autoCompact?}` | Trigger compaction, or toggle auto-compaction |
| POST | `/api/policy` | `{policy}` | Switch policy |
| POST | `/api/mode` | `{mode}` | `play`, `step` or `fast` |
| POST | `/api/speed` | `{ms}` | Pace delay |
| POST | `/api/step` | | Release one step |
| POST | `/api/unsafe` | `{enabled, runDemo?, threads?, size?}` | Toggle unsafe mode or run S-08 race demo (L7) |
| POST | `/api/scenario/:id` | | Load a lesson's starting state |
| POST | `/api/compare` | `{seed?, n?, poolSize?, autoCompact?}` | Run deterministic seeded workload under all 3 policies (`S-13`) and return measured metrics |
| GET | `/api/snapshot` | | Full current state |
| WS | `/ws` | | Server pushes events |

Error responses: `{ "error": "message", "code": "BAD_REQUEST|NOT_FOUND|CONFLICT" }` with matching HTTP status (400, 404, 409).

### Snapshot JSON

```json
{
  "total": 1000,
  "policy": "BEST_FIT",
  "blocks": [
    { "id": 1, "start": 0,   "size": 100, "state": "USED", "pid": 101 },
    { "id": 2, "start": 100, "size": 900, "state": "FREE", "pid": 0 }
  ],
  "stats": { "used": 100, "free": 900, "freeBlocks": 1, "largestFree": 900,
             "extFrag": 0.0, "allocOk": 1, "allocFail": 0, "compactions": 0 },
  "queue": { "depth": 0, "capacity": 5, "empty": 5, "full": 0 },
  "processes": [ { "pid": 101, "size": 100, "state": "running", "start": 0 } ],
  "mode": "play", "unsafe": false, "autoCompact": false, "seq": 17
}
```

Event schema: see `animation.md` section 4.

## 7. Key concepts (quick reference)

- **Split:** a chosen hole larger than the request becomes *used part* + *remainder hole*. Exact fit leaves no zero-size block.
- **Coalescing:** after a free, merge with the previous and/or next block if free.
- **Compaction:** relocate used blocks to the low end in address order, then one free block remains at the high end.
- **External fragmentation:** `1 − largest_free / total_free` (0 when total_free is 0).
- **Producer-consumer:** producers `sem_wait(empty)` → lock → write → unlock → `sem_post(full)`. Consumer is the mirror image.
- **Race demo:** in unsafe mode, check-then-act on a hole without the lock, plus a short delay, so two threads claim the same hole.

## 8. Fixed design decisions (do not change without team agreement)

1. One **allocator thread** is the only consumer, which simplifies locking.
2. Process threads **do not touch the pool directly**; they only enqueue requests.
3. Frontend never mutates memory state. It only renders events and snapshots.
4. **Block ids are stable** and never reused within a run.
5. **Lock order:** queue mutex, then pool mutex, and never hold both longer than needed. Never `sem_wait` while holding the pool mutex.
6. Snapshots are copied under the pool lock, then serialized *outside* it.
7. Compaction holds the pool lock for its entire duration.

## 9. Glossary

See `PRD.md` section 13.

## 10. Document map

| File | Contents |
|---|---|
| `setup.md` | Install, build, run, troubleshooting |
| `PRD.md` | Goals, requirements, acceptance criteria |
| `scenario.md` | Functional scenarios S-01 to S-15 |
| `animation.md` | Event catalogue, lessons L1 to L8, animation implementation |
| `context.md` | This file |
| `rules.md` | Coding, concurrency, event, API, git and testing rules |
| `plan.md` | Phases, work division, per-feature delivery |
