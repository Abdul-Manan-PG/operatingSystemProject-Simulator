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

/* ----------------------------------------------------------------------------
 * Phase 4 (F4 Compaction): exclusive-lock relocation (FR-10, FR-11, FR-19, R-C15)
 * ---------------------------------------------------------------------------- */

static void emit_compact_start(EventBus *bus, int blocks_to_move) {
    if (bus == NULL) {
        return;
    }
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return;
    }
    cJSON_AddNumberToObject(obj, "blocksToMove", blocks_to_move);
    emit_json_event(bus, EV_COMPACT_START, 0, obj);
}

static void emit_block_moved(EventBus *bus, int pid, int block_id, int from, int to) {
    if (bus == NULL) {
        return;
    }
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return;
    }
    cJSON_AddNumberToObject(obj, "blockId", block_id);
    cJSON_AddNumberToObject(obj, "from", from);
    cJSON_AddNumberToObject(obj, "to", to);
    emit_json_event(bus, EV_BLOCK_MOVED, pid, obj);
}

static void emit_compact_end(EventBus *bus, int free_start, int free_size) {
    if (bus == NULL) {
        return;
    }
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return;
    }
    cJSON_AddNumberToObject(obj, "freeStart", free_start);
    cJSON_AddNumberToObject(obj, "freeSize", free_size);
    emit_json_event(bus, EV_COMPACT_END, 0, obj);
}

int pool_compact_locked(MemoryPool *p) {
    if (p == NULL || p->head == NULL) {
        return -1;
    }

    /* Pass 1: inspect layout without mutating anything. */
    int cursor = 0;
    int blocks_to_move = 0;
    int free_blocks = 0;
    for (const Block *cur = p->head; cur != NULL; cur = cur->next) {
        if (cur->state == BLOCK_USED) {
            if (cur->start != cursor) {
                blocks_to_move++;
            }
            cursor += cur->size;
        } else {
            free_blocks++;
        }
    }

    int free_start = cursor;
    int free_size = p->total_size - free_start;

    /* Already-compact fast path: no moves, no counter increment, start+end only. */
    if (blocks_to_move == 0 && free_blocks <= 1) {
        emit_compact_start(p->events, 0);
        emit_compact_end(p->events, free_start, free_size);
        return 0;
    }

    /* Pre-allocate consolidated FREE block before mutating list (safe on OOM). */
    Block *merged_free = NULL;
    if (free_size > 0) {
        merged_free = (Block *)malloc(sizeof(Block));
        if (merged_free == NULL) {
            return -1;
        }
    }

    emit_compact_start(p->events, blocks_to_move);

    /* Pass 2: slide USED blocks to low addresses preserving stable block IDs (R-M7). */
    Block *used_head = NULL;
    Block *used_tail = NULL;
    Block *cur = p->head;
    int write_addr = 0;
    int moved = 0;

    while (cur != NULL) {
        Block *next = cur->next;
        if (cur->state == BLOCK_FREE) {
            free(cur);
        } else {
            if (cur->start != write_addr) {
                int from = cur->start;
                cur->start = write_addr;
                moved++;
                emit_block_moved(p->events, cur->pid, cur->id, from, write_addr);
            }
            cur->prev = used_tail;
            cur->next = NULL;
            if (used_tail != NULL) {
                used_tail->next = cur;
            } else {
                used_head = cur;
            }
            used_tail = cur;
            write_addr += cur->size;
        }
        cur = next;
    }

    if (merged_free != NULL) {
        merged_free->id    = p->next_block_id++;
        merged_free->start = write_addr;
        merged_free->size  = free_size;
        merged_free->state = BLOCK_FREE;
        merged_free->pid   = 0;
        merged_free->prev  = used_tail;
        merged_free->next  = NULL;
        if (used_tail != NULL) {
            used_tail->next = merged_free;
        } else {
            used_head = merged_free;
        }
    }

    p->head = used_head;
    p->compactions++;

    emit_compact_end(p->events, write_addr, free_size);
    emit_stats_locked(p);
    return moved;
}

int pool_compact_ex(MemoryPool *p) {
    if (p == NULL) {
        return -1;
    }
    if (pthread_mutex_lock(&p->lock) != 0) {
        return -1;
    }
    int moved = pool_compact_locked(p);
    (void)pthread_mutex_unlock(&p->lock);
    return moved;
}

void pool_compact(MemoryPool *p) {
    (void)pool_compact_ex(p);
}
