#include "memsim.h"

#include "cJSON.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void free_block_list(Block *head) {
    Block *cur = head;
    while (cur != NULL) {
        Block *next = cur->next;
        free(cur);
        cur = next;
    }
}

int pool_init(MemoryPool *p, int size, Policy pol) {
    if (p == NULL || size <= 0) {
        return -1;
    }

    memset(p, 0, sizeof(*p));

    Block *initial = (Block *)malloc(sizeof(Block));
    if (initial == NULL) {
        return -1;
    }

    initial->id    = 1;
    initial->start = 0;
    initial->size  = size;
    initial->state = BLOCK_FREE;
    initial->pid   = 0;
    initial->next  = NULL;
    initial->prev  = NULL;

    if (pthread_mutex_init(&p->lock, NULL) != 0) {
        free(initial);
        return -1;
    }
    if (pthread_mutex_init(&p->holder_lock, NULL) != 0) {
        (void)pthread_mutex_destroy(&p->lock);
        free(initial);
        return -1;
    }

    p->head          = initial;
    p->total_size    = size;
    p->policy        = pol;
    p->alloc_ok      = 0;
    p->alloc_fail    = 0;
    p->compactions   = 0;
    p->next_block_id = 2;
    p->unsafe_mode   = 0;
    return 0;
}

void pool_destroy(MemoryPool *p) {
    if (p == NULL) {
        return;
    }

    if (pthread_mutex_lock(&p->lock) == 0) {
        free_block_list(p->head);
        p->head = NULL;
        p->total_size = 0;
        (void)pthread_mutex_unlock(&p->lock);
    }

    (void)pthread_mutex_destroy(&p->holder_lock);
    (void)pthread_mutex_destroy(&p->lock);
}

int pool_reset(MemoryPool *p, int size, Policy pol) {
    if (p == NULL || size <= 0) {
        return -1;
    }

    Block *initial = (Block *)malloc(sizeof(Block));
    if (initial == NULL) {
        return -1;
    }

    initial->id    = 1;
    initial->start = 0;
    initial->size  = size;
    initial->state = BLOCK_FREE;
    initial->pid   = 0;
    initial->next  = NULL;
    initial->prev  = NULL;

    if (pthread_mutex_lock(&p->lock) != 0) {
        free(initial);
        return -1;
    }

    free_block_list(p->head);
    p->head          = initial;
    p->total_size    = size;
    p->policy        = pol;
    p->alloc_ok      = 0;
    p->alloc_fail    = 0;
    p->compactions   = 0;
    p->next_block_id = 2;
    p->auto_compact  = 0;
    /* Preserve p->events and p->unsafe_mode. */

    (void)pthread_mutex_unlock(&p->lock);
    return 0;
}

void pool_snapshot(SimContext *ctx, Snapshot *out) {
    if (ctx == NULL || out == NULL) {
        return;
    }

    memset(out, 0, sizeof(*out));

    /* Copy pool metadata under pool->lock, then release immediately (R-C17). */
    if (pthread_mutex_lock(&ctx->pool.lock) == 0) {
        out->total        = ctx->pool.total_size;
        out->policy       = ctx->pool.policy;
        out->unsafe       = ctx->pool.unsafe_mode;
        out->auto_compact = ctx->pool.auto_compact;

        int count = 0;
        for (const Block *cur = ctx->pool.head;
             cur != NULL && count < MAX_SNAPSHOT_BLOCKS;
             cur = cur->next) {
            out->blocks[count].id    = cur->id;
            out->blocks[count].start = cur->start;
            out->blocks[count].size  = cur->size;
            out->blocks[count].state = cur->state;
            out->blocks[count].pid   = cur->pid;
            count++;
        }
        out->block_count = count;
        stats_compute(&ctx->pool, &out->stats);

        (void)pthread_mutex_unlock(&ctx->pool.lock);
    }

    /* Populate remaining fields outside pool->lock (R-C11, R-C17). */
    queue_get_stats(&ctx->queue, &out->queue);
    out->process_count = proc_snapshot_copy(&ctx->processes,
                                            out->processes,
                                            MAX_PROCESSES);
    out->mode = event_bus_get_mode(&ctx->events);
    out->seq  = event_bus_current_seq(&ctx->events);
}

bool pool_validate(const MemoryPool *p) {
    if (p == NULL || p->total_size <= 0 || p->head == NULL) {
        return false;
    }

    int expected_start = 0;
    int used_sum = 0;
    int free_sum = 0;
    const Block *prev = NULL;

    for (const Block *cur = p->head; cur != NULL; cur = cur->next) {
        /* R-M5: no block has size <= 0 */
        if (cur->size <= 0) {
            return false;
        }
        /* R-M1, R-M2: sorted, contiguous, non-overlapping starting at 0 */
        if (cur->start != expected_start) {
            return false;
        }
        if (cur->prev != prev) {
            return false;
        }
        /* R-M6: PID consistency */
        if (cur->state == BLOCK_FREE && cur->pid != 0) {
            return false;
        }
        if (cur->state == BLOCK_USED && cur->pid <= 0) {
            return false;
        }
        /* R-M4: no two adjacent blocks are both free */
        if (prev != NULL &&
            prev->state == BLOCK_FREE &&
            cur->state == BLOCK_FREE) {
            return false;
        }

        if (cur->state == BLOCK_USED) {
            used_sum += cur->size;
        } else {
            free_sum += cur->size;
        }

        expected_start += cur->size;
        prev = cur;
    }

    /* R-M2, R-M3: last ends at total_size and used + free == total_size */
    if (expected_start != p->total_size) {
        return false;
    }
    if (used_sum + free_sum != p->total_size) {
        return false;
    }

    return true;
}

static void emit_race_event(EventBus *bus,
                            const char *kind,
                            const int *ids,
                            int id_count) {
    if (bus == NULL) {
        return;
    }
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return;
    }
    cJSON_AddStringToObject(obj, "kind", kind);
    cJSON *arr = cJSON_AddArrayToObject(obj, "blockIds");
    if (arr != NULL) {
        for (int i = 0; i < id_count; i++) {
            cJSON_AddItemToArray(arr, cJSON_CreateNumber(ids[i]));
        }
    }
    char *text = cJSON_PrintUnformatted(obj);
    cJSON_Delete(obj);
    if (text != NULL) {
        emit_event(bus, EV_RACE_DETECTED, 0, text);
        cJSON_free(text);
    }
}

bool pool_validate_and_emit(const MemoryPool *p) {
    if (p == NULL || p->total_size <= 0 || p->head == NULL) {
        return false;
    }

    int overlap_ids[16];
    int overlap_count = 0;
    bool has_overlap = false;
    int used_sum = 0;
    int free_sum = 0;

    for (const Block *cur = p->head; cur != NULL; cur = cur->next) {
        if (cur->state == BLOCK_USED) {
            used_sum += cur->size;
        } else {
            free_sum += cur->size;
        }

        /* Check against previous blocks for any address range overlap. */
        int cur_end = cur->start + cur->size;
        for (const Block *other = p->head; other != cur; other = other->next) {
            int other_end = other->start + other->size;
            if (cur->start < other_end && other->start < cur_end) {
                has_overlap = true;
                if (overlap_count + 2 <= 16) {
                    overlap_ids[overlap_count++] = other->id;
                    overlap_ids[overlap_count++] = cur->id;
                }
            }
        }
    }

    if (has_overlap) {
        emit_race_event(p->events, "OVERLAP", overlap_ids, overlap_count);
        return false;
    }

    if (used_sum + free_sum != p->total_size) {
        int id_buf[1];
        id_buf[0] = p->head->id;
        emit_race_event(p->events, "TOTAL_MISMATCH", id_buf, 1);
        return false;
    }

    return pool_validate(p);
}

void pool_set_policy(MemoryPool *p, Policy pol) {
    if (p == NULL) {
        return;
    }
    if (pthread_mutex_lock(&p->lock) == 0) {
        p->policy = pol;
        (void)pthread_mutex_unlock(&p->lock);
    }
}

void pool_set_unsafe(MemoryPool *p, int enabled) {
    if (p == NULL) {
        return;
    }
    if (pthread_mutex_lock(&p->lock) == 0) {
        p->unsafe_mode = enabled ? 1 : 0;
        (void)pthread_mutex_unlock(&p->lock);
    }
}

void pool_set_auto_compact(MemoryPool *p, int enabled) {
    if (p == NULL) {
        return;
    }
    if (pthread_mutex_lock(&p->lock) == 0) {
        p->auto_compact = enabled ? 1 : 0;
        (void)pthread_mutex_unlock(&p->lock);
    }
}

void pool_set_event_bus(MemoryPool *p, EventBus *bus) {
    if (p == NULL) {
        return;
    }
    if (pthread_mutex_lock(&p->lock) == 0) {
        p->events = bus;
        (void)pthread_mutex_unlock(&p->lock);
    }
}

typedef struct {
    int id;
    int start;
    int size;
    BlockState state;
    int pid;
} BlockSpec;

static Block *build_block_list(const BlockSpec *specs, size_t count) {
    Block *head = NULL;
    Block *tail = NULL;

    for (size_t i = 0; i < count; i++) {
        Block *b = (Block *)malloc(sizeof(Block));
        if (b == NULL) {
            free_block_list(head);
            return NULL;
        }
        b->id    = specs[i].id;
        b->start = specs[i].start;
        b->size  = specs[i].size;
        b->state = specs[i].state;
        b->pid   = specs[i].pid;
        b->prev  = tail;
        b->next  = NULL;

        if (tail != NULL) {
            tail->next = b;
        } else {
            head = b;
        }
        tail = b;
    }
    return head;
}

int pool_load_scenario(MemoryPool *p, const char *scenario_id) {
    if (p == NULL || scenario_id == NULL) {
        return -1;
    }

    static const BlockSpec l1_specs[] = {
        { 1, 0, 1000, BLOCK_FREE, 0 }
    };

    /* Exact 1930 KB S-02 layout (docs/scenario.md §A S-02). */
    static const BlockSpec l2_specs[] = {
        { 1,    0, 100, BLOCK_FREE, 0 },
        { 2,  100,  50, BLOCK_USED, 1 },
        { 3,  150, 500, BLOCK_FREE, 0 },
        { 4,  650,  80, BLOCK_USED, 2 },
        { 5,  730, 200, BLOCK_FREE, 0 },
        { 6,  930,  60, BLOCK_USED, 3 },
        { 7,  990, 300, BLOCK_FREE, 0 },
        { 8, 1290,  40, BLOCK_USED, 4 },
        { 9, 1330, 600, BLOCK_FREE, 0 }
    };

    /* S-04 / L3-none: freeing P2 leaves a 100 KB hole with no free neighbour. */
    static const BlockSpec l3_none_specs[] = {
        { 1,   0, 100, BLOCK_USED, 1 },
        { 2, 100, 100, BLOCK_USED, 2 },
        { 3, 200, 100, BLOCK_USED, 3 },
        { 4, 300, 700, BLOCK_FREE, 0 }
    };

    /* L3-left: freeing P2 merges left with block #1 (0-199). */
    static const BlockSpec l3_left_specs[] = {
        { 1,   0, 100, BLOCK_FREE, 0 },
        { 2, 100, 100, BLOCK_USED, 2 },
        { 3, 200, 100, BLOCK_USED, 3 },
        { 4, 300, 700, BLOCK_FREE, 0 }
    };

    /* L3-right: freeing P1 merges right with block #2 (0-199). */
    static const BlockSpec l3_right_specs[] = {
        { 1,   0, 100, BLOCK_USED, 1 },
        { 2, 100, 100, BLOCK_FREE, 0 },
        { 3, 200, 100, BLOCK_USED, 3 },
        { 4, 300, 700, BLOCK_FREE, 0 }
    };

    /* L3-both: freeing P2 merges left (100) + P2 (50) + right (70) = 220 KB. */
    static const BlockSpec l3_both_specs[] = {
        { 1,   0, 100, BLOCK_FREE, 0 },
        { 2, 100,  50, BLOCK_USED, 2 },
        { 3, 150,  70, BLOCK_FREE, 0 },
        { 4, 220, 180, BLOCK_USED, 3 },
        { 5, 400, 600, BLOCK_FREE, 0 }
    };

    /* L4 / S-03: four 150 KB holes (600 KB total free, 75% external fragmentation). */
    static const BlockSpec l4_specs[] = {
        { 1,   0, 100, BLOCK_USED, 1 },
        { 2, 100, 150, BLOCK_FREE, 0 },
        { 3, 250, 100, BLOCK_USED, 2 },
        { 4, 350, 150, BLOCK_FREE, 0 },
        { 5, 500, 100, BLOCK_USED, 3 },
        { 6, 600, 150, BLOCK_FREE, 0 },
        { 7, 750, 100, BLOCK_USED, 4 },
        { 8, 850, 150, BLOCK_FREE, 0 }
    };

    /* L5 / S-05: 600 KB pool (33.3% external fragmentation, 2 blocks move). */
    static const BlockSpec l5_specs[] = {
        { 1,   0, 100, BLOCK_USED, 1 },
        { 2, 100,  50, BLOCK_FREE, 0 },
        { 3, 150,  80, BLOCK_USED, 2 },
        { 4, 230,  70, BLOCK_FREE, 0 },
        { 5, 300,  60, BLOCK_USED, 3 },
        { 6, 360, 240, BLOCK_FREE, 0 }
    };

    const BlockSpec *specs = NULL;
    size_t count = 0;
    int total_size = 0;
    int next_id = 0;
    int alloc_ok = 0;
    int auto_compact = 0;

    if (strcmp(scenario_id, "L1") == 0) {
        specs      = l1_specs;
        count      = sizeof(l1_specs) / sizeof(l1_specs[0]);
        total_size = 1000;
        next_id    = 2;
        alloc_ok   = 0;
    } else if (strcmp(scenario_id, "L2") == 0) {
        specs      = l2_specs;
        count      = sizeof(l2_specs) / sizeof(l2_specs[0]);
        total_size = 1930;
        next_id    = 10;
        alloc_ok   = 4;
    } else if (strcmp(scenario_id, "L3") == 0 ||
               strcmp(scenario_id, "L3-none") == 0) {
        specs      = l3_none_specs;
        count      = sizeof(l3_none_specs) / sizeof(l3_none_specs[0]);
        total_size = 1000;
        next_id    = 5;
        alloc_ok   = 3;
    } else if (strcmp(scenario_id, "L3-left") == 0) {
        specs      = l3_left_specs;
        count      = sizeof(l3_left_specs) / sizeof(l3_left_specs[0]);
        total_size = 1000;
        next_id    = 5;
        alloc_ok   = 2;
    } else if (strcmp(scenario_id, "L3-right") == 0) {
        specs      = l3_right_specs;
        count      = sizeof(l3_right_specs) / sizeof(l3_right_specs[0]);
        total_size = 1000;
        next_id    = 5;
        alloc_ok   = 2;
    } else if (strcmp(scenario_id, "L3-both") == 0) {
        specs      = l3_both_specs;
        count      = sizeof(l3_both_specs) / sizeof(l3_both_specs[0]);
        total_size = 1000;
        next_id    = 6;
        alloc_ok   = 2;
    } else if (strcmp(scenario_id, "L4") == 0) {
        specs      = l4_specs;
        count      = sizeof(l4_specs) / sizeof(l4_specs[0]);
        total_size = 1000;
        next_id    = 9;
        alloc_ok   = 4;
    } else if (strcmp(scenario_id, "L5") == 0) {
        specs        = l5_specs;
        count        = sizeof(l5_specs) / sizeof(l5_specs[0]);
        total_size   = 600;
        next_id      = 7;
        alloc_ok     = 3;
        auto_compact = 0;
    } else if (strcmp(scenario_id, "L5-s06") == 0) {
        specs        = l4_specs;
        count        = sizeof(l4_specs) / sizeof(l4_specs[0]);
        total_size   = 1000;
        next_id      = 9;
        alloc_ok     = 4;
        auto_compact = 1;
    } else if (strcmp(scenario_id, "L6") == 0) {
        specs        = l1_specs;
        count        = sizeof(l1_specs) / sizeof(l1_specs[0]);
        total_size   = 1000;
        next_id      = 2;
        alloc_ok     = 0;
        auto_compact = 0;
    } else if (strcmp(scenario_id, "L7") == 0) {
        specs        = l1_specs;
        count        = sizeof(l1_specs) / sizeof(l1_specs[0]);
        total_size   = 1000;
        next_id      = 2;
        alloc_ok     = 0;
        auto_compact = 0;
    } else if (strcmp(scenario_id, "L8") == 0) {
        specs        = l1_specs;
        count        = sizeof(l1_specs) / sizeof(l1_specs[0]);
        total_size   = 1000;
        next_id      = 2;
        alloc_ok     = 0;
        auto_compact = 0;
    } else {
        return -1;
    }

    Block *new_head = build_block_list(specs, count);
    if (new_head == NULL) {
        return -1;
    }

    if (pthread_mutex_lock(&p->lock) != 0) {
        free_block_list(new_head);
        return -1;
    }

    free_block_list(p->head);
    p->head          = new_head;
    p->total_size    = total_size;
    p->next_block_id = next_id;
    p->alloc_ok      = alloc_ok;
    p->alloc_fail    = 0;
    p->compactions   = 0;
    p->auto_compact  = auto_compact;
    if (strcmp(scenario_id, "L7") == 0) {
        p->unsafe_mode = 0;
    } else if (strcmp(scenario_id, "L8") == 0) {
        p->unsafe_mode = 0;
        p->policy      = FIRST_FIT;
    }
    /* Preserve p->policy and p->events for non-L8 presets. */

    (void)pthread_mutex_unlock(&p->lock);
    return 0;
}

const char *policy_to_string(Policy pol) {
    switch (pol) {
        case FIRST_FIT: return "FIRST_FIT";
        case BEST_FIT:  return "BEST_FIT";
        case WORST_FIT: return "WORST_FIT";
        default:        return "FIRST_FIT";
    }
}

bool policy_from_string(const char *str, Policy *out) {
    if (str == NULL || out == NULL) {
        return false;
    }
    if (strcmp(str, "first") == 0 || strcmp(str, "FIRST_FIT") == 0) {
        *out = FIRST_FIT;
        return true;
    }
    if (strcmp(str, "best") == 0 || strcmp(str, "BEST_FIT") == 0) {
        *out = BEST_FIT;
        return true;
    }
    if (strcmp(str, "worst") == 0 || strcmp(str, "WORST_FIT") == 0) {
        *out = WORST_FIT;
        return true;
    }
    return false;
}
