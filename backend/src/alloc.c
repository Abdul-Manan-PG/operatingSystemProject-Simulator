#include "memsim.h"

#include "cJSON.h"

#include <stdlib.h>

/* Phase 1 (F1 Allocation): First Fit, Best Fit, Worst Fit with deterministic
 * lowest-address tie-breaking (R-M8), exact-fit handling (R-M5), failure reason
 * classification (FR-6), and event emission (animation.md §4). */

const char *alloc_fail_reason_to_string(AllocFailReason reason) {
    switch (reason) {
        case ALLOC_OK:                return "OK";
        case ALLOC_FAIL_FRAGMENTED:   return "FRAGMENTED";
        case ALLOC_FAIL_INSUFFICIENT: return "INSUFFICIENT";
        case ALLOC_FAIL_INVALID:      return "INVALID";
        default:                      return "INVALID";
    }
}

static void emit_json_event(EventBus *bus, EventType type, int pid, cJSON *obj) {
    if (obj == NULL) {
        return;
    }
    if (bus != NULL) {
        char *text = cJSON_PrintUnformatted(obj);
        if (text != NULL) {
            emit_event(bus, type, pid, text);
            cJSON_free(text);
        }
    }
    cJSON_Delete(obj);
}

static void emit_stats_locked(const MemoryPool *p) {
    if (p->events == NULL) {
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
    emit_json_event(p->events, EV_STATS_UPDATED, 0, obj);
}

static void emit_fit_scan(EventBus *bus, int pid, const Block *b, bool fits) {
    if (bus == NULL) {
        return;
    }
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return;
    }
    cJSON_AddNumberToObject(obj, "blockId", b->id);
    cJSON_AddNumberToObject(obj, "start", b->start);
    cJSON_AddNumberToObject(obj, "size", b->size);
    cJSON_AddBoolToObject(obj, "fits", fits ? 1 : 0);
    emit_json_event(bus, EV_FIT_SCAN, pid, obj);
}

static void emit_alloc_failed(EventBus *bus,
                              int pid,
                              int size,
                              AllocFailReason reason,
                              int total_free,
                              int largest_free) {
    if (bus == NULL) {
        return;
    }
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return;
    }
    cJSON_AddNumberToObject(obj, "pid", pid);
    cJSON_AddNumberToObject(obj, "size", size);
    cJSON_AddStringToObject(obj, "reason", alloc_fail_reason_to_string(reason));
    cJSON_AddNumberToObject(obj, "totalFree", total_free);
    cJSON_AddNumberToObject(obj, "largest", largest_free);
    emit_json_event(bus, EV_ALLOC_FAILED, pid, obj);
}

static void emit_fit_chosen(EventBus *bus, int pid, int block_id, Policy policy) {
    if (bus == NULL) {
        return;
    }
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return;
    }
    cJSON_AddNumberToObject(obj, "blockId", block_id);
    cJSON_AddStringToObject(obj, "policy", policy_to_string(policy));
    emit_json_event(bus, EV_FIT_CHOSEN, pid, obj);
}

static void emit_block_split(EventBus *bus,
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
    emit_json_event(bus, EV_BLOCK_SPLIT, pid, obj);
}

static Block *find_candidate_locked(MemoryPool *p,
                                    int pid,
                                    int size,
                                    int *total_free_out,
                                    int *largest_free_out) {
    Block *chosen = NULL;
    int total_free = 0;
    int largest_free = 0;

    for (Block *cur = p->head; cur != NULL; cur = cur->next) {
        if (cur->state != BLOCK_FREE) {
            continue;
        }

        total_free += cur->size;
        if (cur->size > largest_free) {
            largest_free = cur->size;
        }

        bool fits = (cur->size >= size);
        emit_fit_scan(p->events, pid, cur, fits);

        if (!fits) {
            continue;
        }

        if (p->policy == FIRST_FIT) {
            chosen = cur;
            break;
        }
        /* Strict < / > preserves lowest start address on ties (R-M8). */
        if (p->policy == BEST_FIT) {
            if (chosen == NULL || cur->size < chosen->size) {
                chosen = cur;
            }
        } else if (p->policy == WORST_FIT) {
            if (chosen == NULL || cur->size > chosen->size) {
                chosen = cur;
            }
        }
    }

    *total_free_out = total_free;
    *largest_free_out = largest_free;
    return chosen;
}

static int pool_alloc_attempt_locked(MemoryPool *p,
                                     int pid,
                                     int size,
                                     AllocFailReason *reason_out) {
    if (size > p->total_size) {
        PoolStats st;
        stats_compute(p, &st);
        p->alloc_fail++;
        emit_alloc_failed(p->events, pid, size, ALLOC_FAIL_INSUFFICIENT,
                          st.free, st.largest_free);
        emit_stats_locked(p);
        *reason_out = ALLOC_FAIL_INSUFFICIENT;
        return -1;
    }

    int total_free = 0;
    int largest_free = 0;
    Block *chosen = find_candidate_locked(p, pid, size, &total_free, &largest_free);

    if (chosen == NULL) {
        AllocFailReason reason = (total_free >= size)
                                     ? ALLOC_FAIL_FRAGMENTED
                                     : ALLOC_FAIL_INSUFFICIENT;
        p->alloc_fail++;
        emit_alloc_failed(p->events, pid, size, reason, total_free, largest_free);
        emit_stats_locked(p);
        *reason_out = reason;
        return -1;
    }

    emit_fit_chosen(p->events, pid, chosen->id, p->policy);

    int old_id = chosen->id;
    int alloc_start = chosen->start;

    if (chosen->size == size) {
        /* Exact fit: consume whole block, leave no zero-size remainder (R-M5). */
        int used_id = p->next_block_id++;
        chosen->id    = used_id;
        chosen->state = BLOCK_USED;
        chosen->pid   = pid;
        p->alloc_ok++;

        emit_block_split(p->events, pid, old_id, used_id, 0, size, 0);
    } else {
        /* Split: chosen becomes USED part; rem holds leftover FREE hole. */
        Block *rem = (Block *)malloc(sizeof(Block));
        if (rem == NULL) {
            *reason_out = ALLOC_FAIL_INVALID;
            return -1;
        }

        int used_id = p->next_block_id++;
        int rem_id  = p->next_block_id++;
        int rem_size = chosen->size - size;

        rem->id    = rem_id;
        rem->start = alloc_start + size;
        rem->size  = rem_size;
        rem->state = BLOCK_FREE;
        rem->pid   = 0;
        rem->prev  = chosen;
        rem->next  = chosen->next;

        if (chosen->next != NULL) {
            chosen->next->prev = rem;
        }
        chosen->next = rem;

        chosen->id    = used_id;
        chosen->size  = size;
        chosen->state = BLOCK_USED;
        chosen->pid   = pid;
        p->alloc_ok++;

        emit_block_split(p->events, pid, old_id, used_id, rem_id, size, rem_size);
    }

    emit_stats_locked(p);
    *reason_out = ALLOC_OK;
    return alloc_start;
}

int pool_alloc(MemoryPool *p, int pid, int size, AllocFailReason *reason_out) {
    if (reason_out != NULL) {
        *reason_out = ALLOC_FAIL_INVALID;
    }
    if (p == NULL || pid <= 0 || size <= 0) {
        return -1;
    }

    if (pthread_mutex_lock(&p->lock) != 0) {
        return -1;
    }

    AllocFailReason reason = ALLOC_FAIL_INVALID;
    int start = pool_alloc_attempt_locked(p, pid, size, &reason);

    /* S-06: auto-compaction retries exactly once after a FRAGMENTED failure. */
    if (start < 0 && reason == ALLOC_FAIL_FRAGMENTED && p->auto_compact != 0) {
        if (pool_compact_locked(p) >= 0) {
            start = pool_alloc_attempt_locked(p, pid, size, &reason);
        }
    }

    if (reason_out != NULL) {
        *reason_out = reason;
    }
    (void)pthread_mutex_unlock(&p->lock);
    return start;
}
