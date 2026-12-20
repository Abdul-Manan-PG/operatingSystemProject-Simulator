#include "memsim.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void assert_unique_block_ids(const MemoryPool *p) {
    for (const Block *a = p->head; a != NULL; a = a->next) {
        for (const Block *b = a->next; b != NULL; b = b->next) {
            assert(a->id != b->id);
        }
    }
}

static void assert_invariants(const MemoryPool *p) {
    assert(pool_validate(p)); /* checks R-M1..R-M6 including R-M4 no adjacent free */
    assert_unique_block_ids(p);
}

static int count_blocks(const MemoryPool *p) {
    int n = 0;
    for (const Block *cur = p->head; cur != NULL; cur = cur->next) {
        n++;
    }
    return n;
}

static void test_s04_exact_steps(void) {
    MemoryPool pool;
    EventBus bus;
    assert(event_bus_init(&bus) == 0);
    assert(pool_init(&pool, 1000, FIRST_FIT) == 0);
    pool_set_event_bus(&pool, &bus);

    assert(pool_load_scenario(&pool, "L3") == 0);
    assert(count_blocks(&pool) == 4);
    assert_invariants(&pool);

    /* Step 1: Terminate P2 -> 100 KB hole at 100-199, no merge. */
    assert(pool_free_ex(&pool, 2) == 1);
    assert_invariants(&pool);
    assert(count_blocks(&pool) == 4);
    assert(pool.head->next->start == 100 && pool.head->next->size == 100 &&
           pool.head->next->state == BLOCK_FREE);

    SimEvent evs[16];
    int n = event_bus_drain(&bus, evs, 16);
    assert(n == 2);
    assert(evs[0].type == EV_BLOCK_FREED);
    assert(evs[1].type == EV_STATS_UPDATED);

    /* Step 2: Terminate P1 -> merges right -> 0-199 (200 KB). */
    assert(pool_free_ex(&pool, 1) == 1);
    assert_invariants(&pool);
    assert(count_blocks(&pool) == 3);
    assert(pool.head->start == 0 && pool.head->size == 200 &&
           pool.head->state == BLOCK_FREE);

    n = event_bus_drain(&bus, evs, 16);
    assert(n == 3);
    assert(evs[0].type == EV_BLOCK_FREED);
    assert(evs[1].type == EV_BLOCK_MERGED);
    assert(strstr(evs[1].data, "\"side\":\"right\"") != NULL);
    assert(evs[2].type == EV_STATS_UPDATED);

    /* Step 3: Terminate P3 -> merges both sides -> 0-999 (1000 KB). */
    assert(pool_free_ex(&pool, 3) == 1);
    assert_invariants(&pool);
    assert(count_blocks(&pool) == 1);
    assert(pool.head->start == 0 && pool.head->size == 1000 &&
           pool.head->state == BLOCK_FREE && pool.head->next == NULL);

    n = event_bus_drain(&bus, evs, 16);
    assert(n == 3);
    assert(evs[0].type == EV_BLOCK_FREED);
    assert(evs[1].type == EV_BLOCK_MERGED);
    assert(strstr(evs[1].data, "\"side\":\"both\"") != NULL);
    assert(strstr(evs[1].data, "\"newSize\":1000") != NULL);
    assert(evs[2].type == EV_STATS_UPDATED);

    pool_destroy(&pool);
    event_bus_destroy(&bus);
    printf("PASS: test_s04_exact_steps\n");
}

static void test_all_four_merge_cases(void) {
    MemoryPool pool;
    EventBus bus;
    SimEvent evs[16];
    assert(event_bus_init(&bus) == 0);
    assert(pool_init(&pool, 1000, FIRST_FIT) == 0);
    pool_set_event_bus(&pool, &bus);

    /* Case 1: none */
    assert(pool_load_scenario(&pool, "L3-none") == 0);
    assert(pool_free_ex(&pool, 2) == 1);
    assert_invariants(&pool);
    assert(count_blocks(&pool) == 4);
    assert(event_bus_drain(&bus, evs, 16) == 2); /* FREED + STATS */

    /* Case 2: left */
    assert(pool_load_scenario(&pool, "L3-left") == 0);
    assert(pool_free_ex(&pool, 2) == 1);
    assert_invariants(&pool);
    assert(count_blocks(&pool) == 3);
    assert(pool.head->start == 0 && pool.head->size == 200);
    assert(event_bus_drain(&bus, evs, 16) == 3);
    assert(evs[1].type == EV_BLOCK_MERGED);
    assert(strstr(evs[1].data, "\"side\":\"left\"") != NULL);

    /* Case 3: right */
    assert(pool_load_scenario(&pool, "L3-right") == 0);
    assert(pool_free_ex(&pool, 1) == 1);
    assert_invariants(&pool);
    assert(count_blocks(&pool) == 3);
    assert(pool.head->start == 0 && pool.head->size == 200);
    assert(event_bus_drain(&bus, evs, 16) == 3);
    assert(evs[1].type == EV_BLOCK_MERGED);
    assert(strstr(evs[1].data, "\"side\":\"right\"") != NULL);

    /* Case 4: both (100 + 50 + 70 = 220 KB) */
    assert(pool_load_scenario(&pool, "L3-both") == 0);
    assert(pool_free_ex(&pool, 2) == 1);
    assert_invariants(&pool);
    assert(count_blocks(&pool) == 3);
    assert(pool.head->start == 0 && pool.head->size == 220 &&
           pool.head->state == BLOCK_FREE);
    assert(event_bus_drain(&bus, evs, 16) == 3);
    assert(evs[1].type == EV_BLOCK_MERGED);
    assert(strstr(evs[1].data, "\"side\":\"both\"") != NULL);
    assert(strstr(evs[1].data, "\"newSize\":220") != NULL);
    assert(strstr(evs[1].data, "\"removedIds\":[2,3]") != NULL);

    pool_destroy(&pool);
    event_bus_destroy(&bus);
    printf("PASS: test_all_four_merge_cases\n");
}

static void test_s14_double_free_and_unknown_pid(void) {
    MemoryPool pool;
    assert(pool_init(&pool, 1000, FIRST_FIT) == 0);
    assert(pool_load_scenario(&pool, "L3") == 0);

    /* Invalid PIDs */
    assert(pool_free_ex(&pool, 0) == -1);
    assert(pool_free_ex(&pool, -5) == -1);

    /* Unknown PID */
    assert(pool_free_ex(&pool, 999) == 0);
    assert(count_blocks(&pool) == 4);
    assert_invariants(&pool);

    /* Double free */
    assert(pool_free_ex(&pool, 2) == 1);
    assert(pool_free_ex(&pool, 2) == 0);
    assert(count_blocks(&pool) == 4);
    assert_invariants(&pool);

    /* Multi-block PID: allocate two separate blocks for PID 77 and free both. */
    assert(pool_load_scenario(&pool, "L1") == 0);
    AllocFailReason reason = ALLOC_OK;
    assert(pool_alloc(&pool, 77, 100, &reason) == 0);
    assert(pool_alloc(&pool, 88, 100, &reason) == 100);
    assert(pool_alloc(&pool, 77, 100, &reason) == 200);
    assert_invariants(&pool);
    assert(pool_free_ex(&pool, 77) == 2);
    assert_invariants(&pool);
    PoolStats st;
    stats_compute(&pool, &st);
    assert(st.used == 100 && st.free == 900);

    pool_destroy(&pool);
    printf("PASS: test_s14_double_free_and_unknown_pid\n");
}

static void swap_int(int *a, int *b) {
    int tmp = *a;
    *a = *b;
    *b = tmp;
}

static void run_perm_test(int *order, int start, int n, int *perm_count) {
    if (start == n) {
        MemoryPool pool;
        assert(pool_init(&pool, 1000, FIRST_FIT) == 0);
        AllocFailReason reason = ALLOC_OK;
        for (int pid = 1; pid <= n; pid++) {
            assert(pool_alloc(&pool, pid, 200, &reason) >= 0);
        }
        assert_invariants(&pool);

        for (int i = 0; i < n; i++) {
            assert(pool_free_ex(&pool, order[i]) == 1);
            assert_invariants(&pool);
        }

        assert(count_blocks(&pool) == 1);
        assert(pool.head->start == 0 && pool.head->size == 1000 &&
               pool.head->state == BLOCK_FREE);
        pool_destroy(&pool);
        (*perm_count)++;
        return;
    }

    for (int i = start; i < n; i++) {
        swap_int(&order[start], &order[i]);
        run_perm_test(order, start + 1, n, perm_count);
        swap_int(&order[start], &order[i]);
    }
}

static void test_permutation_coalescing(void) {
    int order[5] = { 1, 2, 3, 4, 5 };
    int perm_count = 0;
    run_perm_test(order, 0, 5, &perm_count);
    assert(perm_count == 120);
    printf("PASS: test_permutation_coalescing (%d permutations)\n", perm_count);
}

static void test_seeded_random_alloc_free(void) {
    const unsigned int seed = 42u;
    const Policy policies[3] = { FIRST_FIT, BEST_FIT, WORST_FIT };

    for (int pi = 0; pi < 3; pi++) {
        MemoryPool pool;
        assert(pool_init(&pool, 2000, policies[pi]) == 0);
        srand(seed);

        int active[32];
        int active_count = 0;
        int next_pid = 1;

        for (int step = 0; step < 300; step++) {
            bool do_free = (active_count > 0) && ((rand() % 100) < 45);
            if (do_free) {
                int idx = rand() % active_count;
                int pid = active[idx];
                int freed = pool_free_ex(&pool, pid);
                assert(freed >= 1);
                active[idx] = active[--active_count];
            } else if (active_count < 32) {
                int size = (rand() % 180) + 1;
                AllocFailReason reason = ALLOC_FAIL_INVALID;
                int start = pool_alloc(&pool, next_pid, size, &reason);
                if (start >= 0) {
                    active[active_count++] = next_pid;
                }
                next_pid++;
            }

            if (!pool_validate(&pool)) {
                fprintf(stderr,
                        "FAIL: invariant violated (seed=%u, policy=%s, step=%d)\n",
                        seed, policy_to_string(policies[pi]), step);
                assert(0);
            }
            assert_unique_block_ids(&pool);
        }

        for (int i = 0; i < active_count; i++) {
            assert(pool_free_ex(&pool, active[i]) >= 1);
            assert_invariants(&pool);
        }
        assert(count_blocks(&pool) == 1);
        assert(pool.head->size == 2000 && pool.head->state == BLOCK_FREE);
        pool_destroy(&pool);
    }

    printf("PASS: test_seeded_random_alloc_free (seed=%u)\n", seed);
}

int main(void) {
    test_s04_exact_steps();
    test_all_four_merge_cases();
    test_s14_double_free_and_unknown_pid();
    test_permutation_coalescing();
    test_seeded_random_alloc_free();
    printf("All Phase 2 coalescing tests passed.\n");
    return 0;
}
