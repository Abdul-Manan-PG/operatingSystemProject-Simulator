#include "memsim.h"

#include "cJSON.h"

#include <stdio.h>
#include <stdlib.h>

/* Phase 2 (F2 Deallocation & Coalescing): frees all blocks owned by a PID and
 * merges adjacent free blocks on left, right, or both sides (FR-8, FR-9, R-M4).
 * Compaction (pool_compact) remains a stub until Phase 4 (F4). */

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

static void emit_block_freed(EventBus *bus, int block_id, int pid) {
    if (bus == NULL) {
        return;
    }
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return;
    }
    cJSON_AddNumberToObject(obj, "blockId", block_id);
    cJSON_AddNumberToObject(obj, "pid", pid);
    emit_json_event(bus, EV_BLOCK_FREED, pid, obj);
}

static void emit_block_merged(EventBus *bus,
                              int pid,
                              int kept_id,
                              const int *removed_ids,
                              int removed_count,
                              int new_size,
                              const char *side) {
    if (bus == NULL) {
        return;
    }
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return;
    }
    cJSON_AddNumberToObject(obj, "keptId", kept_id);
    cJSON *arr = cJSON_AddArrayToObject(obj, "removedIds");
    if (arr != NULL) {
        for (int i = 0; i < removed_count; i++) {
            cJSON_AddItemToArray(arr, cJSON_CreateNumber(removed_ids[i]));
        }
    }
    cJSON_AddNumberToObject(obj, "newSize", new_size);
    cJSON_AddStringToObject(obj, "side", side);
    emit_json_event(bus, EV_BLOCK_MERGED, pid, obj);
}

int pool_free_ex(MemoryPool *p, int pid) {
    if (p == NULL || pid <= 0) {
        return -1;
    }

    if (pthread_mutex_lock(&p->lock) != 0) {
        return -1;
    }

    int blocks_freed = 0;
    Block *cur = p->head;

    while (cur != NULL) {
        if (cur->state != BLOCK_USED || cur->pid != pid) {
            cur = cur->next;
            continue;
        }

        cur->state = BLOCK_FREE;
        cur->pid = 0;
        blocks_freed++;
        emit_block_freed(p->events, cur->id, pid);

        bool left_free = (cur->prev != NULL && cur->prev->state == BLOCK_FREE);
        bool right_free = (cur->next != NULL && cur->next->state == BLOCK_FREE);

        if (left_free && right_free) {
            Block *left = cur->prev;
            Block *right = cur->next;
            int removed_ids[2];
            removed_ids[0] = cur->id;
            removed_ids[1] = right->id;

            left->size += cur->size + right->size;
            left->next = right->next;
            if (right->next != NULL) {
                right->next->prev = left;
            }
            free(cur);
            free(right);

            emit_block_merged(p->events, pid, left->id, removed_ids, 2,
                              left->size, "both");
            cur = left->next;
        } else if (left_free) {
            Block *left = cur->prev;
            int removed_ids[1];
            removed_ids[0] = cur->id;

            left->size += cur->size;
            left->next = cur->next;
            if (cur->next != NULL) {
                cur->next->prev = left;
            }
            free(cur);

            emit_block_merged(p->events, pid, left->id, removed_ids, 1,
                              left->size, "left");
            cur = left->next;
        } else if (right_free) {
            Block *right = cur->next;
            int removed_ids[1];
            removed_ids[0] = right->id;

            cur->size += right->size;
            cur->next = right->next;
            if (right->next != NULL) {
                right->next->prev = cur;
            }
            free(right);

            emit_block_merged(p->events, pid, cur->id, removed_ids, 1,
                              cur->size, "right");
            cur = cur->next;
        } else {
            cur = cur->next;
        }
    }

    if (blocks_freed == 0) {
        fprintf(stderr,
                "Warning: pool_free ignored for PID %d (not allocated or double free)\n",
                pid);
    } else {
        emit_stats_locked(p);
    }

    (void)pthread_mutex_unlock(&p->lock);
    return blocks_freed;
}

void pool_free(MemoryPool *p, int pid) {
    (void)pool_free_ex(p, pid);
}

void pool_compact(MemoryPool *p) {
    /* Phase 4 stub (F4 Compaction). */
    (void)p;
}
