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
    assert(pool_validate(p));
    assert_unique_block_ids(p);
}

static void test_s05_exact_compaction(void) {
    MemoryPool pool;
    ProcessTable pt;
    EventBus bus;
    assert(event_bus_init(&bus) == 0);
    assert(proc_table_init(&pt) == 0);
    assert(pool_init(&pool, 600, FIRST_FIT) == 0);
    pool_set_event_bus(&pool, &bus);

    assert(pool_load_scenario(&pool, "L5") == 0);
    proc_table_sync_from_pool(&pt, &pool);
    assert_invariants(&pool);

    PoolStats st;
    stats_compute(&pool, &st);
    assert(st.used == 240 && st.free == 360 && st.free_blocks == 3);
    assert(st.largest_free == 240);
    assert(st.ext_frag >= 0.333 && st.ext_frag <= 0.334);

    int moved = pool_compact_ex(&pool);
    assert(moved == 2);
    assert_invariants(&pool);
    proc_table_refresh_addresses(&pt, &pool);

    /* Exact after layout: P1 0-99, P2 100-179, P3 180-239, FREE 240-599 */
    const Block *b1 = pool.head;
    const Block *b2 = b1->next;
    const Block *b3 = b2->next;
    const Block *b4 = b3->next;
    assert(b1->state == BLOCK_USED && b1->pid == 1 && b1->start == 0 && b1->size == 100);
    assert(b2->state == BLOCK_USED && b2->pid == 2 && b2->start == 100 && b2->size == 80);
    assert(b3->state == BLOCK_USED && b3->pid == 3 && b3->start == 180 && b3->size == 60);
    assert(b4->state == BLOCK_FREE && b4->pid == 0 && b4->start == 240 && b4->size == 360);
    assert(b4->next == NULL);

    /* Process base addresses updated */
    ProcessInfo info;
    assert(proc_find(&pt, 1, &info) == 0 && info.start == 0);
    assert(proc_find(&pt, 2, &info) == 0 && info.start == 100);
    assert(proc_find(&pt, 3, &info) == 0 && info.start == 180);

    stats_compute(&pool, &st);
    assert(st.ext_frag >= -1e-9 && st.ext_frag <= 1e-9);
    assert(st.compactions == 1 && st.free_blocks == 1 && st.largest_free == 360);

    SimEvent evs[16];
    int n = event_bus_drain(&bus, evs, 16);
    assert(n == 5);
    assert(evs[0].type == EV_COMPACT_START);
    assert(strstr(evs[0].data, "\"blocksToMove\":2") != NULL);
    assert(evs[1].type == EV_BLOCK_MOVED && evs[1].pid == 2);
    assert(evs[2].type == EV_BLOCK_MOVED && evs[2].pid == 3);
    assert(evs[3].type == EV_COMPACT_END);
    assert(strstr(evs[3].data, "\"freeStart\":240") != NULL);
    assert(strstr(evs[3].data, "\"freeSize\":360") != NULL);
    assert(evs[4].type == EV_STATS_UPDATED);

    pool_destroy(&pool);
    proc_table_destroy(&pt);
    event_bus_destroy(&bus);
    printf("PASS: test_s05_exact_compaction\n");
}

static void test_s06_fail_compact_retry(void) {
    MemoryPool pool;
    ProcessTable pt;
    EventBus bus;
    assert(event_bus_init(&bus) == 0);
    assert(proc_table_init(&pt) == 0);
    assert(pool_init(&pool, 1000, FIRST_FIT) == 0);
    pool_set_event_bus(&pool, &bus);

    assert(pool_load_scenario(&pool, "L5-s06") == 0);
    assert(pool.auto_compact == 1);
    proc_table_sync_from_pool(&pt, &pool);

    assert(proc_add(&pt, 9, 300) == 0);
    AllocFailReason reason = ALLOC_FAIL_INVALID;
    int start = pool_alloc(&pool, 9, 300, &reason);
    assert(reason == ALLOC_OK);
    assert(start == 400);
    assert(proc_set_running(&pt, 9, start) == 0);
    proc_table_refresh_addresses(&pt, &pool);
    assert_invariants(&pool);

    ProcessInfo p4;
    assert(proc_find(&pt, 4, &p4) == 0 && p4.start == 300);

    PoolStats st;
    stats_compute(&pool, &st);
    assert(st.compactions == 1);
    assert(st.alloc_fail == 1);
    assert(st.alloc_ok == 5);
    assert(st.used == 700 && st.free == 300);
    assert(st.ext_frag >= -1e-9 && st.ext_frag <= 1e-9);

    SimEvent evs[32];
    int n = event_bus_drain(&bus, evs, 32);
    int idx_fail = -1, idx_cstart = -1, idx_cend = -1, idx_chosen = -1, idx_split = -1;
    int moved_count = 0;
    for (int i = 0; i < n; i++) {
        if (evs[i].type == EV_ALLOC_FAILED && idx_fail < 0) idx_fail = i;
        if (evs[i].type == EV_COMPACT_START && idx_cstart < 0) idx_cstart = i;
        if (evs[i].type == EV_BLOCK_MOVED) moved_count++;
        if (evs[i].type == EV_COMPACT_END && idx_cend < 0) idx_cend = i;
        if (evs[i].type == EV_FIT_CHOSEN && idx_chosen < 0) idx_chosen = i;
        if (evs[i].type == EV_BLOCK_SPLIT && idx_split < 0) idx_split = i;
    }
    assert(idx_fail >= 0 && idx_cstart > idx_fail);
    assert(moved_count == 3); /* P2, P3, P4 shifted left */
    assert(idx_cend > idx_cstart);
    assert(idx_chosen > idx_cend && idx_split > idx_chosen);

    pool_destroy(&pool);
    proc_table_destroy(&pt);
    event_bus_destroy(&bus);
    printf("PASS: test_s06_fail_compact_retry\n");
}

static void test_already_compact_noop(void) {
    MemoryPool pool;
    EventBus bus;
    assert(event_bus_init(&bus) == 0);
    assert(pool_init(&pool, 1000, FIRST_FIT) == 0);
    pool_set_event_bus(&pool, &bus);

    AllocFailReason reason = ALLOC_OK;
    assert(pool_alloc(&pool, 1, 250, &reason) == 0);
    assert(pool_alloc(&pool, 2, 150, &reason) == 250);

    SimEvent evs[16];
    (void)event_bus_drain(&bus, evs, 16);

    int moved = pool_compact_ex(&pool);
    assert(moved == 0);
    assert(pool.compactions == 0);
    assert_invariants(&pool);

    int n = event_bus_drain(&bus, evs, 16);
    assert(n == 2);
    assert(evs[0].type == EV_COMPACT_START);
    assert(evs[1].type == EV_COMPACT_END);

    pool_destroy(&pool);
    event_bus_destroy(&bus);
    printf("PASS: test_already_compact_noop\n");
}

static void test_seeded_random_compactions(void) {
    const unsigned int seed = 42u;
    MemoryPool pool;
    EventBus bus;
    assert(event_bus_init(&bus) == 0);
    assert(pool_init(&pool, 1500, FIRST_FIT) == 0);
    pool_set_event_bus(&pool, &bus);
    srand(seed);

    int active[32];
    int active_count = 0;
    int next_pid = 1;

    for (int step = 0; step < 150; step++) {
        int roll = rand() % 100;
        if (roll < 20) {
            SimEvent evs[64];
            (void)event_bus_drain(&bus, evs, 64);
            int moved = pool_compact_ex(&pool);
            assert(moved >= 0);

            int n = event_bus_drain(&bus, evs, 64);
            int move_evs = 0;
            for (int i = 0; i < n; i++) {
                if (evs[i].type == EV_BLOCK_MOVED) {
                    move_evs++;
                }
            }
            if (move_evs != moved) {
                fprintf(stderr, "FAIL: move_evs=%d != moved=%d (seed=%u, step=%d)\n",
                        move_evs, moved, seed, step);
                assert(0);
            }
        } else if (roll < 55 && active_count > 0) {
            int idx = rand() % active_count;
            assert(pool_free_ex(&pool, active[idx]) >= 1);
            active[idx] = active[--active_count];
        } else if (active_count < 32) {
            int size = (rand() % 140) + 1;
            AllocFailReason reason = ALLOC_FAIL_INVALID;
            if (pool_alloc(&pool, next_pid, size, &reason) >= 0) {
                active[active_count++] = next_pid;
            }
            next_pid++;
        }

        if (!pool_validate(&pool)) {
            fprintf(stderr, "FAIL: invariant violated (seed=%u, step=%d)\n", seed, step);
            assert(0);
        }
        assert_unique_block_ids(&pool);
    }

    pool_destroy(&pool);
    event_bus_destroy(&bus);
    printf("PASS: test_seeded_random_compactions (seed=%u)\n", seed);
}

int main(void) {
    test_s05_exact_compaction();
    test_s06_fail_compact_retry();
    test_already_compact_noop();
    test_seeded_random_compactions();
    printf("All Phase 4 compaction tests passed.\n");
    return 0;
}
