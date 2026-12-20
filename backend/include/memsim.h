#ifndef MEMSIM_H
#define MEMSIM_H

#include <pthread.h>
#include <semaphore.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>

/* ============================================================================
 * Frozen Phase 0 Contract — Memory Allocation & Synchronization Simulator
 * See docs/context.md (§5–6) and docs/animation.md (§3–4).
 * Changing structs, enums, or public API requires team agreement (rules.md R-G1).
 * ============================================================================ */

#define QUEUE_CAP           5
#define MAX_PROCESSES       256
#define MAX_SNAPSHOT_BLOCKS 512
#define EVENT_BUF_CAP       512
#define EVENT_DATA_MAX      512
#define MAX_API_BODY        65536

/* ----------------------------------------------------------------------------
 * Core Enums
 * ---------------------------------------------------------------------------- */

typedef enum {
    BLOCK_FREE = 0,
    BLOCK_USED = 1
} BlockState;

typedef enum {
    FIRST_FIT = 0,
    BEST_FIT  = 1,
    WORST_FIT = 2
} Policy;

typedef enum {
    ALLOC_OK                = 0,
    ALLOC_FAIL_FRAGMENTED   = 1,
    ALLOC_FAIL_INSUFFICIENT = 2,
    ALLOC_FAIL_INVALID      = 3
} AllocFailReason;

typedef enum {
    MODE_PLAY = 0,
    MODE_STEP = 1,
    MODE_FAST = 2
} PlaybackMode;

typedef enum {
    PROC_WAITING    = 0,
    PROC_RUNNING    = 1,
    PROC_TERMINATED = 2
} ProcessState;

typedef enum {
    REQ_ALLOC = 0,
    REQ_FREE  = 1,
    REQ_STOP  = 2   /* poison pill for clean shutdown (R-C16) */
} RequestType;

typedef enum {
    EVENT_STATE      = 0,
    EVENT_DECORATIVE = 1
} EventKind;

/* All 19 events from docs/animation.md §4 */
typedef enum {
    EV_REQUEST_CREATED = 0,
    EV_QUEUE_PUT,
    EV_QUEUE_GET,
    EV_SEM_WAIT_BLOCKED,
    EV_SEM_POST,
    EV_MUTEX_LOCK,
    EV_MUTEX_WAIT,
    EV_MUTEX_UNLOCK,
    EV_FIT_SCAN,
    EV_FIT_CHOSEN,
    EV_BLOCK_SPLIT,
    EV_ALLOC_FAILED,
    EV_BLOCK_FREED,
    EV_BLOCK_MERGED,
    EV_COMPACT_START,
    EV_BLOCK_MOVED,
    EV_COMPACT_END,
    EV_RACE_DETECTED,
    EV_STATS_UPDATED,
    EV_TYPE_COUNT
} EventType;

/* ----------------------------------------------------------------------------
 * Core Data Structures
 * ---------------------------------------------------------------------------- */

typedef struct {
    uint64_t seq;
    int64_t t_ms;
    EventType type;
    EventKind kind;
    int pid;
    char data[EVENT_DATA_MAX]; /* valid JSON object string */
} SimEvent;

typedef struct {
    SimEvent buf[EVENT_BUF_CAP];
    int head;
    int tail;
    int count;
    uint64_t next_seq;
    PlaybackMode mode;
    int speed_ms;
    int shutting_down;
    pthread_mutex_t mutex;
    sem_t step_sem;
} EventBus;

typedef struct Block {
    int id;               /* stable, never reused (frontend uses as key, R-M7) */
    int start;            /* start address in KB */
    int size;             /* size in KB */
    BlockState state;
    int pid;              /* 0 if free */
    struct Block *next;
    struct Block *prev;
} Block;

typedef struct {
    Block *head;
    int total_size;
    Policy policy;
    pthread_mutex_t lock; /* guards partition list + stats (R-C10) */
    int alloc_ok;
    int alloc_fail;
    int compactions;
    int next_block_id;
    int unsafe_mode;      /* L7: disables lock, adds race window (R-C20) */
    int auto_compact;     /* F4: if non-zero, compact and retry once on FRAGMENTED */
    pthread_mutex_t holder_lock; /* guards lock_holder for TSan-clean MUTEX_WAIT */
    char lock_holder[32]; /* name of thread currently holding p->lock */
    EventBus *events;     /* optional event bus pointer (NULL-safe for unit tests, R-C7) */
} MemoryPool;

typedef struct {
    int pid;
    int size;
    RequestType type;
} Request;

typedef struct {
    Request buf[QUEUE_CAP];
    int in;
    int out;
    int capacity;
    int depth;
    int shutdown;
    sem_t empty;            /* init capacity */
    sem_t full;             /* init 0 */
    pthread_mutex_t mutex;  /* protects in, out, depth, capacity, shutdown */
    EventBus *events;       /* optional event bus pointer (NULL-safe) */
} RequestQueue;

typedef struct {
    pthread_t tid;
    int pid;
    int active;
    int finished;
} ManagedThread;

typedef struct {
    pthread_t allocator_tid;
    int allocator_running;
    int allocator_busy;
    int stopping;
    ManagedThread workers[MAX_PROCESSES];
    pthread_mutex_t lock;
} ThreadManager;

typedef struct {
    int depth;
    int capacity;
    int empty;
    int full;
} QueueStats;

typedef struct {
    int pid;
    int size;
    int start;
    ProcessState state;
    int active;
} ProcessInfo;

typedef struct {
    ProcessInfo items[MAX_PROCESSES];
    int count;
    pthread_mutex_t lock;
} ProcessTable;

typedef struct {
    int used;
    int free;
    int free_blocks;
    int largest_free;
    double ext_frag;
    int alloc_ok;
    int alloc_fail;
    int compactions;
} PoolStats;

typedef struct {
    Policy policy;
    int alloc_ok;
    int failures;
    double peak_ext_frag;
    int compactions;
    double avg_alloc_time_us;
    int final_used;
    int final_free;
} CompareMetrics;

typedef struct {
    unsigned int seed;
    int n;
    int pool_size;
    int auto_compact;
    CompareMetrics results[3]; /* 0: FIRST_FIT, 1: BEST_FIT, 2: WORST_FIT */
} CompareResult;

typedef struct {
    int id;
    int start;
    int size;
    BlockState state;
    int pid;
} SnapshotBlock;

typedef struct {
    int pid;
    int size;
    ProcessState state;
    int start;
} SnapshotProcess;

typedef struct {
    int total;
    Policy policy;
    SnapshotBlock blocks[MAX_SNAPSHOT_BLOCKS];
    int block_count;
    PoolStats stats;
    QueueStats queue;
    SnapshotProcess processes[MAX_PROCESSES];
    int process_count;
    PlaybackMode mode;
    int unsafe;
    int auto_compact;
    uint64_t seq;
} Snapshot;

typedef struct {
    MemoryPool pool;
    RequestQueue queue;
    ProcessTable processes;
    EventBus events;
    ThreadManager threads;
    unsigned int seed;
    volatile sig_atomic_t *stop_flag;
} SimContext;

/* ----------------------------------------------------------------------------
 * Module Public APIs (R-C6)
 * ---------------------------------------------------------------------------- */

/* memory.c — pool lifecycle, snapshot, validation, configuration */
/* Initializes pool with one FREE block [0, size-1]. Returns 0 on success, -1 on error. */
int  pool_init(MemoryPool *p, int size, Policy pol);
/* Resets pool to one FREE block [0, size-1] under p->lock without destroying p->lock.
 * Safe while allocator thread is alive. Preserves p->events and p->unsafe_mode. */
int  pool_reset(MemoryPool *p, int size, Policy pol);
/* Frees all blocks and destroys pool mutex. Caller ensures no threads use pool. */
void pool_destroy(MemoryPool *p);
/* Copies pool state under pool->lock, then fills queue/process/event fields outside lock (R-C17). */
void pool_snapshot(SimContext *ctx, Snapshot *out);
/* Checks invariants R-M1..R-M6. Caller must hold p->lock unless single-threaded. */
bool pool_validate(const MemoryPool *p);
/* Checks OVERLAP and TOTAL_MISMATCH; emits EV_RACE_DETECTED on violation.
 * Caller must hold p->lock unless single-threaded (e.g. after demo threads join). */
bool pool_validate_and_emit(const MemoryPool *p);
/* Updates allocation policy under p->lock. Applies to subsequent requests only. */
void pool_set_policy(MemoryPool *p, Policy pol);
/* Toggles unsafe_mode flag under p->lock (L7 only, R-C20). */
void pool_set_unsafe(MemoryPool *p, int enabled);
/* Toggles auto_compact flag under p->lock (F4, S-06). */
void pool_set_auto_compact(MemoryPool *p, int enabled);
/* Attaches optional EventBus pointer to pool under p->lock (NULL-safe). */
void pool_set_event_bus(MemoryPool *p, EventBus *bus);
/* Resets pool to a predefined lesson preset ("L1", "L2", "L3", "L3-none",
 * "L3-left", "L3-right", "L3-both", "L4", "L5", "L5-s06", "L6", "L7", "L8") under p->lock.
 * Preserves policy (except L8 which resets to FIRST_FIT) and events pointer. Returns 0 on ok, -1 otherwise. */
int  pool_load_scenario(MemoryPool *p, const char *scenario_id);
const char *policy_to_string(Policy pol);
bool policy_from_string(const char *str, Policy *out);

/* alloc.c — contiguous allocation (F1) */
/* Allocates `size` KB for `pid`. Returns start address or -1 with *reason_out set. */
int pool_alloc(MemoryPool *p, int pid, int size, AllocFailReason *reason_out);
const char *alloc_fail_reason_to_string(AllocFailReason reason);

/* free.c — deallocation, coalescing, compaction (F2, F4) */
/* Frees all blocks owned by `pid` and coalesces adjacent free blocks.
 * Returns number of blocks freed (>0), 0 if PID not found/double free, -1 on invalid pid. */
int  pool_free_ex(MemoryPool *p, int pid);
/* Frees all blocks owned by `pid` and coalesces adjacent free blocks. */
void pool_free(MemoryPool *p, int pid);
/* Compacts used blocks to address 0 and merges remaining free space.
 * Caller must already hold p->lock. Returns blocks relocated (>=0) or -1 on error. */
int  pool_compact_locked(MemoryPool *p);
/* Compacts used blocks to address 0 and merges remaining free space. Holds p->lock (R-C15).
 * Returns blocks relocated (>=0) or -1 on error. */
int  pool_compact_ex(MemoryPool *p);
/* Compacts used blocks to address 0 and merges remaining free space. Holds p->lock (R-C15). */
void pool_compact(MemoryPool *p);

/* queue.c — bounded producer-consumer request queue (F5) */
/* Initializes queue with capacity (1..QUEUE_CAP). Returns 0 on success. */
int  queue_init_cap(RequestQueue *q, int capacity);
/* Initializes semaphores (empty=QUEUE_CAP, full=0) and mutex. Returns 0 on success. */
int  queue_init(RequestQueue *q);
/* Attaches optional EventBus pointer under q->mutex (NULL-safe). */
void queue_set_event_bus(RequestQueue *q, EventBus *bus);
/* Resets queue semaphores and ring indices to capacity (1..QUEUE_CAP). Caller ensures idle. */
int  queue_reset_cap(RequestQueue *q, int capacity);
/* Marks queue shutting down and wakes all blocked producers (R-C16). */
void queue_signal_shutdown(RequestQueue *q);
/* Enqueues REQ_STOP poison pill after shutdown so consumer exits cleanly (R-C16). */
void queue_put_stop(RequestQueue *q);
/* Destroys queue semaphores and mutex. */
void queue_destroy(RequestQueue *q);
/* Producer: waits on empty, locks mutex, writes item, unlocks, posts full (R-C13). */
void queue_put(RequestQueue *q, Request r);
/* Consumer: waits on full, locks mutex, reads item, unlocks, posts empty (R-C13). */
Request queue_get(RequestQueue *q);
/* Reads current queue depth and semaphore counts safely under q->mutex. */
void queue_get_stats(RequestQueue *q, QueueStats *out);

/* threads.c — allocator worker & process producer threads (F5, F6) */
/* Starts the single consumer allocator thread (Phase 5). Returns 0 on success. */
int  threads_start_allocator(SimContext *ctx);
/* Sends REQ_STOP poison pill and joins all managed threads (Phase 5, R-C16). */
void threads_stop_allocator(SimContext *ctx);
/* Spawns a simulated process producer thread (Phase 5). Returns 0 on success. */
int  threads_spawn_process(SimContext *ctx, int pid, int size, int hold_ms);
/* Joins any producer threads that have already finished. */
void threads_reap_finished(SimContext *ctx);
/* Joins all active producer threads and waits until queue drains to 0. */
void threads_wait_idle(SimContext *ctx);
/* Runs the S-08 multi-threaded race demo (safe or unsafe gated by p->unsafe_mode).
 * Returns number of invariant violations detected (0 in safe mode, >0 in unsafe mode),
 * or -1 on invalid arguments / unsafe_mode disabled. */
int  pool_run_race_demo(MemoryPool *p, int num_threads, int req_size, int unsafe_flag);

/* process.c — PID lifecycle table (F3) */
/* Initializes process table mutex and clears entries. Returns 0 on success. */
int  proc_table_init(ProcessTable *pt);
/* Destroys process table mutex. */
void proc_table_destroy(ProcessTable *pt);
/* Adds a process record as PROC_WAITING. Returns 0 ok, -2 duplicate active PID, -1 invalid/full. */
int  proc_add(ProcessTable *pt, int pid, int size);
/* Marks an active process PROC_RUNNING with base address `start`. Returns 0 ok, -1 otherwise. */
int  proc_set_running(ProcessTable *pt, int pid, int start);
/* Removes a process record (e.g. after allocation failure so retries succeed). */
int  proc_remove(ProcessTable *pt, int pid);
/* Finds process by PID. Returns 0 if found and writes *out, -1 otherwise. */
int  proc_find(ProcessTable *pt, int pid, ProcessInfo *out);
/* Marks active process terminated by PID. Returns 0 if found, -1 otherwise. */
int  proc_terminate(ProcessTable *pt, int pid);
/* Copies active process records into snapshot array (thread-safe). */
int  proc_snapshot_copy(ProcessTable *pt, SnapshotProcess *out, int max_out);
/* Rebuilds ProcessTable from current USED blocks in pool. Never nests pool->lock and pt->lock. */
void proc_table_sync_from_pool(ProcessTable *pt, MemoryPool *p);
/* Updates `start` base addresses for PROC_RUNNING entries after compaction.
 * Never nests pool->lock and pt->lock (R-C11). */
void proc_table_refresh_addresses(ProcessTable *pt, MemoryPool *p);

/* stats.c — fragmentation, utilization & policy comparison (F3, F7) */
/* Computes statistics by walking p->head. Caller must hold p->lock unless single-threaded. */
void stats_compute(const MemoryPool *p, PoolStats *out);
/* Runs identical deterministic seeded workload under FIRST_FIT, BEST_FIT, and WORST_FIT.
 * Returns 0 on success, -1 on invalid args or invariant failure. */
int  pool_run_compare(unsigned int seed, int n, int pool_size, int auto_compact, CompareResult *out);

/* events.c — thread-safe event bus & pacing (Phase 0 / F5) */
/* Initializes event bus mutex, step semaphore, and ring buffer. Returns 0 on success. */
int  event_bus_init(EventBus *bus);
/* Unblocks any waiter and destroys event bus primitives. */
void event_bus_destroy(EventBus *bus);
/* Emits an event with monotonic seq. Drops oldest decorative event if full (R-C18). */
void emit_event(EventBus *bus, EventType type, int pid, const char *json_data);
/* Drains up to max_out events in FIFO order. Returns number drained. */
int  event_bus_drain(EventBus *bus, SimEvent *out, int max_out);
void event_bus_set_mode(EventBus *bus, PlaybackMode mode);
void event_bus_set_speed(EventBus *bus, int speed_ms);
/* Releases one step waiter in MODE_STEP. */
void event_bus_step(EventBus *bus);
/* Signals shutdown so any blocked pace() returns immediately. */
void event_bus_shutdown(EventBus *bus);
uint64_t event_bus_current_seq(EventBus *bus);
PlaybackMode event_bus_get_mode(EventBus *bus);
/* Pacing hook: play sleeps speed_ms, step waits on step_sem, fast returns immediately. */
void pace(EventBus *bus);
const char *event_type_name(EventType type);
EventKind   event_type_kind(EventType type);
const char *mode_to_string(PlaybackMode mode);
bool        mode_from_string(const char *str, PlaybackMode *out);

/* api.c — HTTP/WebSocket server & CLI fallback */
/* Runs Mongoose HTTP/WebSocket server until *ctx->stop_flag becomes non-zero. */
int api_run_server(SimContext *ctx, int port);
/* Runs terminal menu fallback when launched with --cli. */
int api_run_cli(SimContext *ctx);
/* Runs the scripted 9-step S-15 end-to-end demo in terminal (Fast mode). */
int api_run_cli_demo(SimContext *ctx);

#endif /* MEMSIM_H */
