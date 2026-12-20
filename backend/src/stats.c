#include "memsim.h"

#include <stdint.h>
#include <string.h>
#include <time.h>

#define MAX_COMPARE_N 500

typedef struct {
    int pid;
    int size;
    int do_free;
    int free_pick;
} CompareOp;

static uint32_t xorshift32(uint32_t *state) {
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

void stats_compute(const MemoryPool *p, PoolStats *out) {
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    if (p == NULL) {
        return;
    }

    int used = 0;
    int free_total = 0;
    int free_blocks = 0;
    int largest_free = 0;

    for (const Block *cur = p->head; cur != NULL; cur = cur->next) {
        if (cur->state == BLOCK_USED) {
            used += cur->size;
        } else {
            free_total += cur->size;
            free_blocks++;
            if (cur->size > largest_free) {
                largest_free = cur->size;
            }
        }
    }

    out->used         = used;
    out->free         = free_total;
    out->free_blocks  = free_blocks;
    out->largest_free = largest_free;
    out->ext_frag     = (free_total == 0)
                            ? 0.0
                            : (1.0 - (double)largest_free / (double)free_total);
    out->alloc_ok     = p->alloc_ok;
    out->alloc_fail   = p->alloc_fail;
    out->compactions  = p->compactions;
}

int pool_run_compare(unsigned int seed,
                     int n,
                     int pool_size,
                     int auto_compact,
                     CompareResult *out) {
    if (out == NULL || n < 1 || n > MAX_COMPARE_N ||
        pool_size < 100 || pool_size > 1000000) {
        return -1;
    }

    memset(out, 0, sizeof(*out));
    out->seed         = seed;
    out->n            = n;
    out->pool_size    = pool_size;
    out->auto_compact = auto_compact ? 1 : 0;

    CompareOp ops[MAX_COMPARE_N];
    uint32_t rng_state = (seed == 0u) ? 0x9E3779B9u : (uint32_t)seed;

    for (int i = 0; i < n; i++) {
        ops[i].pid       = i + 1;
        ops[i].size      = 20 + (int)(xorshift32(&rng_state) % 181u); /* 20..200 KB */
        ops[i].do_free   = (i >= 3 && (xorshift32(&rng_state) % 100u) < 35u) ? 1 : 0;
        ops[i].free_pick = (int)(xorshift32(&rng_state) & 0x7FFFFFFFu);
    }

    static const Policy policies[3] = { FIRST_FIT, BEST_FIT, WORST_FIT };

    for (int k = 0; k < 3; k++) {
        MemoryPool p;
        if (pool_init(&p, pool_size, policies[k]) != 0) {
            return -1;
        }
        p.events       = NULL;
        p.auto_compact = auto_compact ? 1 : 0;

        int active_pids[MAX_COMPARE_N];
        int active_count = 0;
        double peak_ext_frag = 0.0;
        double total_alloc_us = 0.0;
        int alloc_attempts = 0;

        PoolStats st;
        memset(&st, 0, sizeof(st));

        for (int i = 0; i < n; i++) {
            if (ops[i].do_free && active_count > 0) {
                int idx = ops[i].free_pick % active_count;
                int victim = active_pids[idx];
                (void)pool_free_ex(&p, victim);
                active_pids[idx] = active_pids[active_count - 1];
                active_count--;
            }

            AllocFailReason reason = ALLOC_OK;
            struct timespec t0;
            struct timespec t1;
            (void)clock_gettime(CLOCK_MONOTONIC, &t0);
            int start = pool_alloc(&p, ops[i].pid, ops[i].size, &reason);
            (void)clock_gettime(CLOCK_MONOTONIC, &t1);

            double elapsed_us =
                (double)(t1.tv_sec - t0.tv_sec) * 1e6 +
                (double)(t1.tv_nsec - t0.tv_nsec) / 1e3;
            if (elapsed_us >= 0.0) {
                total_alloc_us += elapsed_us;
                alloc_attempts++;
            }

            if (start >= 0 && active_count < MAX_COMPARE_N) {
                active_pids[active_count++] = ops[i].pid;
            }

            stats_compute(&p, &st);
            if (st.ext_frag > peak_ext_frag) {
                peak_ext_frag = st.ext_frag;
            }
        }

        if (!pool_validate(&p)) {
            pool_destroy(&p);
            return -1;
        }

        stats_compute(&p, &st);

        CompareMetrics *m = &out->results[k];
        m->policy            = policies[k];
        m->alloc_ok          = p.alloc_ok;
        m->failures          = p.alloc_fail;
        m->peak_ext_frag     = peak_ext_frag;
        m->compactions       = p.compactions;
        m->avg_alloc_time_us = (alloc_attempts > 0)
                                   ? (total_alloc_us / (double)alloc_attempts)
                                   : 0.0;
        m->final_used        = st.used;
        m->final_free        = st.free;

        pool_destroy(&p);
    }

    return 0;
}
