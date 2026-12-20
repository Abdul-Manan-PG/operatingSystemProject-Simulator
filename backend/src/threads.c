#include "memsim.h"

#include "cJSON.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Phase 5 (F5): single allocator consumer thread + managed producer threads.
 * Zero detached threads (R-C16). Only the allocator mutates the pool (R-C14). */

typedef struct {
    SimContext *ctx;
    int pid;
    int size;
    int hold_ms;
    int slot_idx;
} ProcThreadArgs;

static void sleep_ms_short(int ms) {
    if (ms <= 0) {
        return;
    }
    struct timespec req;
    req.tv_sec = ms / 1000;
    req.tv_nsec = (long)(ms % 1000) * 1000000L;
    while (nanosleep(&req, &req) == -1 && errno == EINTR) {
        /* Continue remaining sleep on interruption. */
    }
}

static void emit_request_created(EventBus *bus, int pid, int size) {
    if (bus == NULL) {
        return;
    }
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return;
    }
    cJSON_AddNumberToObject(obj, "pid", pid);
    cJSON_AddNumberToObject(obj, "size", size);
    char *text = cJSON_PrintUnformatted(obj);
    cJSON_Delete(obj);
    if (text != NULL) {
        emit_event(bus, EV_REQUEST_CREATED, pid, text);
        cJSON_free(text);
    }
}

static void set_allocator_busy(ThreadManager *tm, int busy) {
    if (pthread_mutex_lock(&tm->lock) == 0) {
        tm->allocator_busy = busy;
        (void)pthread_mutex_unlock(&tm->lock);
    }
}

static bool is_allocator_busy(ThreadManager *tm) {
    bool busy = false;
    if (pthread_mutex_lock(&tm->lock) == 0) {
        busy = (tm->allocator_busy != 0);
        (void)pthread_mutex_unlock(&tm->lock);
    }
    return busy;
}

static void *allocator_main(void *arg) {
    SimContext *ctx = (SimContext *)arg;

    for (;;) {
        Request r = queue_get(&ctx->queue);
        if (r.type == REQ_STOP) {
            break;
        }

        set_allocator_busy(&ctx->threads, 1);

        if (r.type == REQ_ALLOC) {
            AllocFailReason reason = ALLOC_OK;
            int start = pool_alloc(&ctx->pool, r.pid, r.size, &reason);
            if (start >= 0) {
                (void)proc_set_running(&ctx->processes, r.pid, start);
                proc_table_refresh_addresses(&ctx->processes, &ctx->pool);
            } else {
                (void)proc_remove(&ctx->processes, r.pid);
            }
            set_allocator_busy(&ctx->threads, 0);
            /* R-C19: pace() is always called outside pool->lock. */
            pace(&ctx->events);
        } else if (r.type == REQ_FREE) {
            (void)pool_free_ex(&ctx->pool, r.pid);
            (void)proc_terminate(&ctx->processes, r.pid);
            set_allocator_busy(&ctx->threads, 0);
            pace(&ctx->events);
        } else {
            set_allocator_busy(&ctx->threads, 0);
        }
    }

    return NULL;
}

static bool is_stopping(ThreadManager *tm) {
    bool stop = true;
    if (pthread_mutex_lock(&tm->lock) == 0) {
        stop = (tm->stopping != 0);
        (void)pthread_mutex_unlock(&tm->lock);
    }
    return stop;
}

static void *process_thread_main(void *arg) {
    ProcThreadArgs *a = (ProcThreadArgs *)arg;
    SimContext *ctx = a->ctx;
    int pid = a->pid;
    int size = a->size;
    int hold_ms = a->hold_ms;
    int slot = a->slot_idx;
    free(a);

    emit_request_created(&ctx->events, pid, size);

    Request alloc_req;
    alloc_req.pid = pid;
    alloc_req.size = size;
    alloc_req.type = REQ_ALLOC;
    queue_put(&ctx->queue, alloc_req);

    if (hold_ms > 0) {
        int remaining = hold_ms;
        while (remaining > 0 && !is_stopping(&ctx->threads)) {
            int chunk = (remaining > 20) ? 20 : remaining;
            sleep_ms_short(chunk);
            remaining -= chunk;
        }
        if (!is_stopping(&ctx->threads)) {
            Request free_req;
            free_req.pid = pid;
            free_req.size = 0;
            free_req.type = REQ_FREE;
            queue_put(&ctx->queue, free_req);
        }
    }

    if (pthread_mutex_lock(&ctx->threads.lock) == 0) {
        ctx->threads.workers[slot].finished = 1;
        (void)pthread_mutex_unlock(&ctx->threads.lock);
    }
    return NULL;
}

int threads_start_allocator(SimContext *ctx) {
    if (ctx == NULL) {
        return -1;
    }

    memset(&ctx->threads, 0, sizeof(ctx->threads));
    if (pthread_mutex_init(&ctx->threads.lock, NULL) != 0) {
        return -1;
    }

    if (pthread_create(&ctx->threads.allocator_tid, NULL, allocator_main, ctx) != 0) {
        (void)pthread_mutex_destroy(&ctx->threads.lock);
        return -1;
    }

    ctx->threads.allocator_running = 1;
    return 0;
}

void threads_reap_finished(SimContext *ctx) {
    if (ctx == NULL) {
        return;
    }

    pthread_t to_join[MAX_PROCESSES];
    int join_count = 0;

    if (pthread_mutex_lock(&ctx->threads.lock) == 0) {
        for (int i = 0; i < MAX_PROCESSES; i++) {
            if (ctx->threads.workers[i].active && ctx->threads.workers[i].finished) {
                to_join[join_count++] = ctx->threads.workers[i].tid;
                ctx->threads.workers[i].active = 0;
                ctx->threads.workers[i].finished = 0;
                ctx->threads.workers[i].pid = 0;
            }
        }
        (void)pthread_mutex_unlock(&ctx->threads.lock);
    }

    for (int i = 0; i < join_count; i++) {
        (void)pthread_join(to_join[i], NULL);
    }
}

int threads_spawn_process(SimContext *ctx, int pid, int size, int hold_ms) {
    if (ctx == NULL || pid <= 0 || size <= 0 || hold_ms < 0) {
        return -1;
    }

    threads_reap_finished(ctx);

    ProcThreadArgs *args = (ProcThreadArgs *)malloc(sizeof(ProcThreadArgs));
    if (args == NULL) {
        return -1;
    }

    int slot = -1;
    if (pthread_mutex_lock(&ctx->threads.lock) == 0) {
        if (!ctx->threads.stopping) {
            for (int i = 0; i < MAX_PROCESSES; i++) {
                if (!ctx->threads.workers[i].active) {
                    slot = i;
                    ctx->threads.workers[i].active = 1;
                    ctx->threads.workers[i].finished = 0;
                    ctx->threads.workers[i].pid = pid;
                    break;
                }
            }
        }
        (void)pthread_mutex_unlock(&ctx->threads.lock);
    }

    if (slot < 0) {
        free(args);
        return -1;
    }

    args->ctx = ctx;
    args->pid = pid;
    args->size = size;
    args->hold_ms = hold_ms;
    args->slot_idx = slot;

    if (pthread_create(&ctx->threads.workers[slot].tid,
                       NULL, process_thread_main, args) != 0) {
        if (pthread_mutex_lock(&ctx->threads.lock) == 0) {
            ctx->threads.workers[slot].active = 0;
            ctx->threads.workers[slot].finished = 0;
            ctx->threads.workers[slot].pid = 0;
            (void)pthread_mutex_unlock(&ctx->threads.lock);
        }
        free(args);
        return -1;
    }

    return 0;
}

static void join_all_workers(SimContext *ctx) {
    pthread_t to_join[MAX_PROCESSES];
    int join_count = 0;

    if (pthread_mutex_lock(&ctx->threads.lock) == 0) {
        for (int i = 0; i < MAX_PROCESSES; i++) {
            if (ctx->threads.workers[i].active) {
                to_join[join_count++] = ctx->threads.workers[i].tid;
                ctx->threads.workers[i].active = 0;
                ctx->threads.workers[i].finished = 0;
                ctx->threads.workers[i].pid = 0;
            }
        }
        (void)pthread_mutex_unlock(&ctx->threads.lock);
    }

    for (int i = 0; i < join_count; i++) {
        (void)pthread_join(to_join[i], NULL);
    }
}

void threads_wait_idle(SimContext *ctx) {
    if (ctx == NULL) {
        return;
    }
    join_all_workers(ctx);

    for (int tries = 0; tries < 500; tries++) {
        QueueStats qs;
        queue_get_stats(&ctx->queue, &qs);
        if (qs.depth == 0 && !is_allocator_busy(&ctx->threads)) {
            break;
        }
        sleep_ms_short(5);
    }
}

void threads_stop_allocator(SimContext *ctx) {
    if (ctx == NULL) {
        return;
    }

    if (pthread_mutex_lock(&ctx->threads.lock) == 0) {
        ctx->threads.stopping = 1;
        (void)pthread_mutex_unlock(&ctx->threads.lock);
    }

    /* R-C16: wake all step-waiters and blocked producers before joining. */
    event_bus_shutdown(&ctx->events);
    queue_signal_shutdown(&ctx->queue);

    join_all_workers(ctx);

    if (ctx->threads.allocator_running) {
        queue_put_stop(&ctx->queue);
        (void)pthread_join(ctx->threads.allocator_tid, NULL);
        ctx->threads.allocator_running = 0;
    }

    (void)pthread_mutex_destroy(&ctx->threads.lock);
}

/* ----------------------------------------------------------------------------
 * Phase 6 (F6): S-08 Mutex vs Race Condition Demonstration (L7)
 * ---------------------------------------------------------------------------- */

static void emit_mutex_ev(EventBus *bus,
                          EventType type,
                          int pid,
                          const char *thread_name,
                          const char *holder) {
    if (bus == NULL) {
        return;
    }
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return;
    }
    cJSON_AddStringToObject(obj, "thread", thread_name);
    if (holder != NULL) {
        cJSON_AddStringToObject(obj, "holder", holder);
    }
    char *text = cJSON_PrintUnformatted(obj);
    cJSON_Delete(obj);
    if (text != NULL) {
        emit_event(bus, type, pid, text);
        cJSON_free(text);
    }
}

static void emit_demo_split(EventBus *bus,
                            int pid,
                            int old_id,
                            int used_id,
                            int rem_id,
                            int used_size,
                            int rem_size) {
    if (bus == NULL) {
        return;
    }
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return;
    }
    cJSON_AddNumberToObject(obj, "blockId", old_id);
    cJSON_AddNumberToObject(obj, "usedId", used_id);
    cJSON_AddNumberToObject(obj, "remainderId", rem_id);
    cJSON_AddNumberToObject(obj, "pid", pid);
    cJSON_AddNumberToObject(obj, "usedSize", used_size);
    cJSON_AddNumberToObject(obj, "remSize", rem_size);
    char *text = cJSON_PrintUnformatted(obj);
    cJSON_Delete(obj);
    if (text != NULL) {
        emit_event(bus, EV_BLOCK_SPLIT, pid, text);
        cJSON_free(text);
    }
}

static void emit_pool_stats_event(const MemoryPool *p) {
    if (p == NULL || p->events == NULL) {
        return;
    }
    PoolStats st;
    stats_compute(p, &st);
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return;
    }
    cJSON_AddNumberToObject(obj, "used", st.used);
    cJSON_AddNumberToObject(obj, "free", st.free);
    cJSON_AddNumberToObject(obj, "freeBlocks", st.free_blocks);
    cJSON_AddNumberToObject(obj, "largestFree", st.largest_free);
    cJSON_AddNumberToObject(obj, "extFrag", st.ext_frag);
    cJSON_AddNumberToObject(obj, "allocOk", st.alloc_ok);
    cJSON_AddNumberToObject(obj, "allocFail", st.alloc_fail);
    cJSON_AddNumberToObject(obj, "compactions", st.compactions);
    char *text = cJSON_PrintUnformatted(obj);
    cJSON_Delete(obj);
    if (text != NULL) {
        emit_event(p->events, EV_STATS_UPDATED, 0, text);
        cJSON_free(text);
    }
}

typedef struct {
    MemoryPool *pool;
    int pid;
    int req_size;
    int unsafe_flag;
    int hold_ms;
    int ready_count;
    int total_threads;
    int go;
    pthread_mutex_t gate_lock;
    pthread_cond_t gate_cond;
} RaceDemoShared;

typedef struct {
    RaceDemoShared *shared;
    int pid;
} RaceWorkerArgs;

static void race_gate_wait(RaceDemoShared *sh) {
    if (pthread_mutex_lock(&sh->gate_lock) == 0) {
        sh->ready_count++;
        if (sh->ready_count >= sh->total_threads) {
            sh->go = 1;
            (void)pthread_cond_broadcast(&sh->gate_cond);
        } else {
            while (!sh->go) {
                (void)pthread_cond_wait(&sh->gate_cond, &sh->gate_lock);
            }
        }
        (void)pthread_mutex_unlock(&sh->gate_lock);
    }
}

static void *race_worker_safe(void *arg) {
    RaceWorkerArgs *wa = (RaceWorkerArgs *)arg;
    RaceDemoShared *sh = wa->shared;
    MemoryPool *p = sh->pool;
    int pid = wa->pid;
    free(wa);

    char tname[24];
    (void)snprintf(tname, sizeof(tname), "P%d", pid);
    emit_request_created(p->events, pid, sh->req_size);

    race_gate_wait(sh);

    if (pthread_mutex_trylock(&p->lock) != 0) {
        char holder[32];
        holder[0] = '\0';
        if (pthread_mutex_lock(&p->holder_lock) == 0) {
            (void)snprintf(holder, sizeof(holder), "%s", p->lock_holder);
            (void)pthread_mutex_unlock(&p->holder_lock);
        }
        emit_mutex_ev(p->events, EV_MUTEX_WAIT, pid, tname,
                      holder[0] != '\0' ? holder : "other");
        if (pthread_mutex_lock(&p->lock) != 0) {
            return NULL;
        }
    }

    if (pthread_mutex_lock(&p->holder_lock) == 0) {
        (void)snprintf(p->lock_holder, sizeof(p->lock_holder), "%s", tname);
        (void)pthread_mutex_unlock(&p->holder_lock);
    }
    emit_mutex_ev(p->events, EV_MUTEX_LOCK, pid, tname, NULL);

    /* Perform serialized split inside critical section. */
    Block *chosen = NULL;
    for (Block *cur = p->head; cur != NULL; cur = cur->next) {
        if (cur->state == BLOCK_FREE && cur->size >= sh->req_size) {
            chosen = cur;
            break;
        }
    }
    if (chosen != NULL) {
        int old_id = chosen->id;
        int start = chosen->start;
        if (chosen->size == sh->req_size) {
            int used_id = p->next_block_id++;
            chosen->id = used_id;
            chosen->state = BLOCK_USED;
            chosen->pid = pid;
            p->alloc_ok++;
            emit_demo_split(p->events, pid, old_id, used_id, 0, sh->req_size, 0);
        } else {
            Block *rem = (Block *)malloc(sizeof(Block));
            if (rem != NULL) {
                int used_id = p->next_block_id++;
                int rem_id = p->next_block_id++;
                int rem_size = chosen->size - sh->req_size;
                rem->id = rem_id;
                rem->start = start + sh->req_size;
                rem->size = rem_size;
                rem->state = BLOCK_FREE;
                rem->pid = 0;
                rem->prev = chosen;
                rem->next = chosen->next;
                if (chosen->next != NULL) {
                    chosen->next->prev = rem;
                }
                chosen->next = rem;
                chosen->id = used_id;
                chosen->size = sh->req_size;
                chosen->state = BLOCK_USED;
                chosen->pid = pid;
                p->alloc_ok++;
                emit_demo_split(p->events, pid, old_id, used_id, rem_id,
                                sh->req_size, rem_size);
            }
        }
        emit_pool_stats_event(p);
    }

    if (sh->hold_ms > 0) {
        sleep_ms_short(sh->hold_ms);
    }

    if (pthread_mutex_lock(&p->holder_lock) == 0) {
        p->lock_holder[0] = '\0';
        (void)pthread_mutex_unlock(&p->holder_lock);
    }
    emit_mutex_ev(p->events, EV_MUTEX_UNLOCK, pid, tname, NULL);
    (void)pthread_mutex_unlock(&p->lock);
    return NULL;
}

static void *race_worker_unsafe(void *arg) {
    RaceWorkerArgs *wa = (RaceWorkerArgs *)arg;
    RaceDemoShared *sh = wa->shared;
    MemoryPool *p = sh->pool;
    int pid = wa->pid;
    free(wa);

    emit_request_created(p->events, pid, sh->req_size);
    race_gate_wait(sh);

    /* Deliberate check-then-act race (R-C20, S-08):
     * Read free hole WITHOUT holding p->lock, then sleep before claiming it. */
    int seen_id = 0;
    int seen_start = 0;
    int seen_size = 0;
    bool found = false;

    if (pthread_mutex_lock(&p->holder_lock) == 0) {
        for (const Block *cur = p->head; cur != NULL; cur = cur->next) {
            if (cur->state == BLOCK_FREE && cur->size >= sh->req_size) {
                seen_id = cur->id;
                seen_start = cur->start;
                seen_size = cur->size;
                found = true;
                break;
            }
        }
        (void)pthread_mutex_unlock(&p->holder_lock);
    }

    if (!found) {
        return NULL;
    }

    /* Race window so sibling threads read the exact same free hole. */
    sleep_ms_short(4);

    /* Link node safely (prevents heap corruption/leaks under Valgrind) while
     * intentionally claiming the stale `seen_start` address -> real OVERLAP. */
    Block *dup = (Block *)malloc(sizeof(Block));
    if (dup == NULL) {
        return NULL;
    }

    if (pthread_mutex_lock(&p->holder_lock) == 0) {
        int used_id = p->next_block_id++;
        dup->id = used_id;
        dup->start = seen_start;
        dup->size = sh->req_size;
        dup->state = BLOCK_USED;
        dup->pid = pid;
        dup->prev = NULL;
        dup->next = p->head;
        if (p->head != NULL) {
            p->head->prev = dup;
        }
        p->head = dup;
        p->alloc_ok++;

        int rem_size = (seen_size > sh->req_size) ? (seen_size - sh->req_size) : 0;
        emit_demo_split(p->events, pid, seen_id, used_id, 0, sh->req_size, rem_size);
        emit_pool_stats_event(p);
        (void)pthread_mutex_unlock(&p->holder_lock);
    } else {
        free(dup);
    }
    return NULL;
}

int pool_run_race_demo(MemoryPool *p, int num_threads, int req_size, int unsafe_flag) {
    if (p == NULL || req_size <= 0) {
        return -1;
    }
    if (num_threads < 2) {
        num_threads = 2;
    }
    if (num_threads > 8) {
        num_threads = 8;
    }

    /* R-C20: unsafe mode is ONLY reachable when explicitly toggled on pool. */
    if (unsafe_flag != 0 && p->unsafe_mode == 0) {
        return -1;
    }

    RaceDemoShared sh;
    memset(&sh, 0, sizeof(sh));
    sh.pool = p;
    sh.req_size = req_size;
    sh.unsafe_flag = unsafe_flag;
    sh.hold_ms = (num_threads <= 4 && unsafe_flag == 0) ? 5 : 0;
    sh.total_threads = num_threads;

    if (pthread_mutex_init(&sh.gate_lock, NULL) != 0) {
        return -1;
    }
    if (pthread_cond_init(&sh.gate_cond, NULL) != 0) {
        (void)pthread_mutex_destroy(&sh.gate_lock);
        return -1;
    }

    pthread_t tids[8];
    int spawned = 0;
    for (int i = 0; i < num_threads; i++) {
        RaceWorkerArgs *wa = (RaceWorkerArgs *)malloc(sizeof(RaceWorkerArgs));
        if (wa == NULL) {
            break;
        }
        wa->shared = &sh;
        wa->pid = 301 + i;
        if (pthread_create(&tids[i], NULL,
                           unsafe_flag ? race_worker_unsafe : race_worker_safe,
                           wa) != 0) {
            free(wa);
            break;
        }
        spawned++;
    }

    /* Release barrier if fewer threads spawned than planned. */
    if (spawned < num_threads) {
        if (pthread_mutex_lock(&sh.gate_lock) == 0) {
            sh.total_threads = spawned;
            if (sh.ready_count >= sh.total_threads) {
                sh.go = 1;
                (void)pthread_cond_broadcast(&sh.gate_cond);
            }
            (void)pthread_mutex_unlock(&sh.gate_lock);
        }
    }

    for (int i = 0; i < spawned; i++) {
        (void)pthread_join(tids[i], NULL);
    }

    (void)pthread_cond_destroy(&sh.gate_cond);
    (void)pthread_mutex_destroy(&sh.gate_lock);

    int violations = 0;
    if (pthread_mutex_lock(&p->lock) == 0) {
        if (!pool_validate_and_emit(p)) {
            violations = 1;
        }
        (void)pthread_mutex_unlock(&p->lock);
    }
    return violations;
}
