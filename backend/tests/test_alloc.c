#include "memsim.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void assert_unique_block_ids(const MemoryPool *p) {
    /* R-M7: block IDs are unique across the partition list. */
    for (const Block *a = p->head; a != NULL; a = a->next) {
        for (const Block *b = a->next; b != NULL; b = b->next) {
            assert(a->id != b->id);
        }
    }
}

static void assert_invariants(const MemoryPool *p) {
    assert(pool_validate(p));
    assert_unique_block_ids(p);
}

static void test_s01_init_and_split(void) {
    MemoryPool pool;
    EventBus bus;
    assert(event_bus_init(&bus) == 0);
    assert(pool_init(&pool, 1000, FIRST_FIT) == 0);
    pool_set_event_bus(&pool, &bus);

    assert_invariants(&pool);

    AllocFailReason reason = ALLOC_FAIL_INVALID;
    int start1 = pool_alloc(&pool, 101, 200, &reason);
    assert(start1 == 0 && reason == ALLOC_OK);
    assert_invariants(&pool);

    int start2 = pool_alloc(&pool, 102, 300, &reason);
    assert(start2 == 200 && reason == ALLOC_OK);
    assert_invariants(&pool);

    /* Verify exact layout: P101 [0,199], P102 [200,499], FREE [500,999]. */
    assert(pool.head != NULL && pool.head->state == BLOCK_USED &&
           pool.head->pid == 101 && pool.head->start == 0 && pool.head->size == 200);
    assert(pool.head->next != NULL && pool.head->next->state == BLOCK_USED &&
           pool.head->next->pid == 102 && pool.head->next->start == 200 &&
           pool.head->next->size == 300);
    assert(pool.head->next->next != NULL && pool.head->next->next->state == BLOCK_FREE &&
           pool.head->next->next->pid == 0 && pool.head->next->next->start == 500 &&
           pool.head->next->next->size == 500);
    assert(pool.head->next->next->next == NULL);

    PoolStats st;
    stats_compute(&pool, &st);
    assert(st.used == 500 && st.free == 500 && st.free_blocks == 1);
    assert(st.alloc_ok == 2 && st.alloc_fail == 0);

    /* Verify event sequence for first allocation: FIT_SCAN, FIT_CHOSEN, BLOCK_SPLIT, STATS_UPDATED. */
    SimEvent evs[16];
    int n = event_bus_drain(&bus, evs, 16);
    assert(n == 8);
    assert(evs[0].type == EV_FIT_SCAN);
    assert(evs[1].type == EV_FIT_CHOSEN);
    assert(evs[2].type == EV_BLOCK_SPLIT);
    assert(evs[3].type == EV_STATS_UPDATED);
    assert(evs[4].type == EV_FIT_SCAN);
    assert(evs[5].type == EV_FIT_CHOSEN);
    assert(evs[6].type == EV_BLOCK_SPLIT);
    assert(evs[7].type == EV_STATS_UPDATED);

    pool_destroy(&pool);
    event_bus_destroy(&bus);
    printf("PASS: test_s01_init_and_split\n");
}

static void assert_s02_policy(Policy pol, int expected_start, int expected_rem_size,
                              int expected_rem_start, int expected_scans) {
    MemoryPool pool;
    EventBus bus;
    assert(event_bus_init(&bus) == 0);
    assert(pool_init(&pool, 1000, pol) == 0);
    pool_set_event_bus(&pool, &bus);

    assert(pool_load_scenario(&pool, "L2") == 0);
    assert(pool.total_size == 1930);
    assert(pool.policy == pol);
    assert_invariants(&pool);

    AllocFailReason reason = ALLOC_FAIL_INVALID;
    int start = pool_alloc(&pool, 5, 212, &reason);
    assert(reason == ALLOC_OK);
    assert(start == expected_start);
    assert_invariants(&pool);

    const Block *used = NULL;
    for (const Block *cur = pool.head; cur != NULL; cur = cur->next) {
        if (cur->state == BLOCK_USED && cur->pid == 5) {
            used = cur;
            break;
        }
    }
    assert(used != NULL && used->start == expected_start && used->size == 212);
    assert(used->next != NULL && used->next->state == BLOCK_FREE);
    assert(used->next->start == expected_rem_start && used->next->size == expected_rem_size);

    SimEvent evs[16];
    int n = event_bus_drain(&bus, evs, 16);
    int scans = 0;
    for (int i = 0; i < n; i++) {
        if (evs[i].type == EV_FIT_SCAN) {
            scans++;
        }
    }
    assert(scans == expected_scans);

    pool_destroy(&pool);
    event_bus_destroy(&bus);
}

static void test_s02_first_best_worst_fit(void) {
    /* S-02 exact numbers from docs/scenario.md */
    assert_s02_policy(FIRST_FIT,  150, 288,  362, 2);
    assert_s02_policy(BEST_FIT,   990,  88, 1202, 5);
    assert_s02_policy(WORST_FIT, 1330, 388, 1542, 5);
    printf("PASS: test_s02_first_best_worst_fit\n");
}

static void test_s14_allocation_edge_cases(void) {
    MemoryPool pool;
    EventBus bus;
    assert(event_bus_init(&bus) == 0);
    assert(pool_init(&pool, 1000, FIRST_FIT) == 0);
    pool_set_event_bus(&pool, &bus);

    AllocFailReason reason = ALLOC_OK;

    /* Invalid size / PID */
    assert(pool_alloc(&pool, 1, 0, &reason) == -1 && reason == ALLOC_FAIL_INVALID);
    assert(pool_alloc(&pool, 1, -50, &reason) == -1 && reason == ALLOC_FAIL_INVALID);
    assert(pool_alloc(&pool, 0, 100, &reason) == -1 && reason == ALLOC_FAIL_INVALID);

    /* Size greater than total pool */
    assert(pool_alloc(&pool, 1, 1500, &reason) == -1 && reason == ALLOC_FAIL_INSUFFICIENT);
    assert(pool.alloc_fail == 1);

    /* Exact fit leaves no zero-size remainder (R-M5) */
    int s = pool_alloc(&pool, 10, 1000, &reason);
    assert(s == 0 && reason == ALLOC_OK);
    assert(pool.head != NULL && pool.head->next == NULL);
    assert(pool.head->state == BLOCK_USED && pool.head->size == 1000);
    assert_invariants(&pool);

    /* Completely full pool fails with INSUFFICIENT, not FRAGMENTED */
    assert(pool_alloc(&pool, 11, 10, &reason) == -1 && reason == ALLOC_FAIL_INSUFFICIENT);

    /* Fragmented failure on L2: total free = 1700, largest = 600, request = 650 */
    assert(pool_load_scenario(&pool, "L2") == 0);
    assert(pool_alloc(&pool, 99, 650, &reason) == -1 && reason == ALLOC_FAIL_FRAGMENTED);
    assert(pool.alloc_fail == 1);
    assert_invariants(&pool);

    /* Deterministic tie-breaking (R-M8): two equal 200 KB holes -> lowest address wins. */
    assert(pool_load_scenario(&pool, "L1") == 0);
    /* Build: [USED 100] [FREE 200 @ 100] [USED 100] [FREE 200 @ 400] [USED 400] */
    assert(pool_alloc(&pool, 1, 100, &reason) == 0);
    assert(pool_alloc(&pool, 2, 200, &reason) == 100);
    assert(pool_alloc(&pool, 3, 100, &reason) == 300);
    assert(pool_alloc(&pool, 4, 200, &reason) == 400);
    assert(pool_alloc(&pool, 5, 400, &reason) == 600);
    /* Mark P2 and P4 free directly (free.c implemented in Phase 2). */
    pool.head->next->state = BLOCK_FREE;
    pool.head->next->pid = 0;
    pool.head->next->next->next->state = BLOCK_FREE;
    pool.head->next->next->next->pid = 0;
    assert_invariants(&pool);

    /* Policy switch mid-run: BEST_FIT chooses lowest address (100). */
    pool_set_policy(&pool, BEST_FIT);
    assert(pool_alloc(&pool, 6, 150, &reason) == 100);
    assert_invariants(&pool);

    /* Reset and verify WORST_FIT also chooses lowest address (100) on equal tie. */
    pool.head->next->state = BLOCK_FREE;
    pool.head->next->pid = 0;
    pool.head->next->size = 200;
    Block *rem = pool.head->next->next;
    pool.head->next->next = rem->next;
    rem->next->prev = pool.head->next;
    free(rem);
    pool.head->next->next->next->state = BLOCK_FREE;
    pool.head->next->next->next->pid = 0;
    pool_set_policy(&pool, WORST_FIT);
    assert(pool_alloc(&pool, 7, 150, &reason) == 100);
    assert_invariants(&pool);

    pool_destroy(&pool);
    event_bus_destroy(&bus);
    printf("PASS: test_s14_allocation_edge_cases\n");
}

static void test_seeded_random_allocations(void) {
    const unsigned int seed = 42u;
    const Policy policies[3] = { FIRST_FIT, BEST_FIT, WORST_FIT };

    for (int pi = 0; pi < 3; pi++) {
        MemoryPool pool;
        assert(pool_init(&pool, 4096, policies[pi]) == 0);
        srand(seed);

        for (int i = 1; i <= 200; i++) {
            int req = (rand() % 64) + 1;
            AllocFailReason reason = ALLOC_FAIL_INVALID;
            int addr = pool_alloc(&pool, i, req, &reason);
            if (!pool_validate(&pool)) {
                fprintf(stderr, "FAIL: invariant violated (seed=%u, policy=%s, iter=%d, req=%d)\n",
                        seed, policy_to_string(policies[pi]), i, req);
                assert(0);
            }
            if (addr >= 0) {
                assert(reason == ALLOC_OK);
            } else {
                assert(reason == ALLOC_FAIL_FRAGMENTED || reason == ALLOC_FAIL_INSUFFICIENT);
            }
        }
        assert_unique_block_ids(&pool);
        pool_destroy(&pool);
    }
    printf("PASS: test_seeded_random_allocations (seed=%u)\n", seed);
}

int main(void) {
    test_s01_init_and_split();
    test_s02_first_best_worst_fit();
    test_s14_allocation_edge_cases();
    test_seeded_random_allocations();
    printf("All Phase 1 allocation tests passed.\n");
    return 0;
}
