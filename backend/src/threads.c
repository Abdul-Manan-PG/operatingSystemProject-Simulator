#include "memsim.h"

#include "cJSON.h"

#include <errno.h>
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
