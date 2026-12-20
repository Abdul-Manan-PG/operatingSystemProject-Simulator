#include "memsim.h"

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

    (void)pthread_mutex_destroy(&p->lock);
}

void pool_snapshot(SimContext *ctx, Snapshot *out) {
    if (ctx == NULL || out == NULL) {
        return;
    }

    memset(out, 0, sizeof(*out));

    /* Copy pool metadata under pool->lock, then release immediately (R-C17). */
    if (pthread_mutex_lock(&ctx->pool.lock) == 0) {
        out->total  = ctx->pool.total_size;
        out->policy = ctx->pool.policy;
        out->unsafe = ctx->pool.unsafe_mode;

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
