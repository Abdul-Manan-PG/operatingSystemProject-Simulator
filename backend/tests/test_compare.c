#include "memsim.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void test_s13_deterministic_same_seed(void) {
    CompareResult r1;
    CompareResult r2;

    assert(pool_run_compare(42u, 50, 1000, 0, &r1) == 0);
    assert(pool_run_compare(42u, 50, 1000, 0, &r2) == 0);

    assert(r1.seed == 42u && r1.n == 50 && r1.pool_size == 1000 && r1.auto_compact == 0);
    assert(r2.seed == 42u && r2.n == 50 && r2.pool_size == 1000 && r2.auto_compact == 0);

    static const Policy expected_policies[3] = { FIRST_FIT, BEST_FIT, WORST_FIT };
    for (int i = 0; i < 3; i++) {
        const CompareMetrics *a = &r1.results[i];
        const CompareMetrics *b = &r2.results[i];

        assert(a->policy == expected_policies[i]);
        assert(b->policy == expected_policies[i]);
        assert(a->alloc_ok == b->alloc_ok);
        assert(a->failures == b->failures);
        assert(a->alloc_ok + a->failures == 50);
        assert(a->compactions == b->compactions);
        assert(a->compactions == 0);
        assert(fabs(a->peak_ext_frag - b->peak_ext_frag) < 1e-12);
        assert(a->final_used == b->final_used);
        assert(a->final_free == b->final_free);
        assert(a->final_used + a->final_free == 1000);
        assert(a->avg_alloc_time_us >= 0.0);
        assert(b->avg_alloc_time_us >= 0.0);
    }

    printf("PASS: test_s13_deterministic_same_seed\n");
}

static void test_s13_auto_compact_and_validation(void) {
    assert(pool_run_compare(42u, 0, 1000, 0, NULL) == -1);

    CompareResult bad;
    assert(pool_run_compare(42u, 0, 1000, 0, &bad) == -1);
    assert(pool_run_compare(42u, 501, 1000, 0, &bad) == -1);
    assert(pool_run_compare(42u, 10, 50, 0, &bad) == -1);

    CompareResult no_compact;
    CompareResult with_compact;
    assert(pool_run_compare(7u, 80, 1000, 0, &no_compact) == 0);
    assert(pool_run_compare(7u, 80, 1000, 1, &with_compact) == 0);

    for (int i = 0; i < 3; i++) {
        assert(with_compact.results[i].alloc_ok + with_compact.results[i].failures == 80);
        assert(with_compact.results[i].final_used + with_compact.results[i].final_free == 1000);
        assert(with_compact.results[i].failures <= no_compact.results[i].failures);
    }

    CompareResult other_seed;
    assert(pool_run_compare(99u, 50, 1000, 0, &other_seed) == 0);
    for (int i = 0; i < 3; i++) {
        assert(other_seed.results[i].alloc_ok + other_seed.results[i].failures == 50);
    }

    printf("PASS: test_s13_auto_compact_and_validation\n");
}

static void test_s15_full_demo_regression(void) {
    SimContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.seed = 42u;

    assert(pool_init(&ctx.pool, 1000, FIRST_FIT) == 0);
    assert(queue_init(&ctx.queue) == 0);
    assert(proc_table_init(&ctx.processes) == 0);
    assert(event_bus_init(&ctx.events) == 0);

    event_bus_set_mode(&ctx.events, MODE_FAST);
    pool_set_event_bus(&ctx.pool, &ctx.events);
    queue_set_event_bus(&ctx.queue, &ctx.events);
    assert(threads_start_allocator(&ctx) == 0);

    /* Step 1: L8 init + S-01 alloc */
    assert(pool_load_scenario(&ctx.pool, "L8") == 0);
    proc_table_sync_from_pool(&ctx.processes, &ctx.pool);
    AllocFailReason reason = ALLOC_OK;
    int s1 = pool_alloc(&ctx.pool, 101, 200, &reason);
    assert(s1 == 0 && reason == ALLOC_OK);
    assert(proc_add(&ctx.processes, 101, 200) == 0);
    assert(proc_set_running(&ctx.processes, 101, s1) == 0);

    /* Step 2: S-07 producer-consumer burst */
    assert(queue_reset_cap(&ctx.queue, 3) == 0);
    for (int pid = 201; pid <= 205; pid++) {
        assert(proc_add(&ctx.processes, pid, 50) == 0);
        assert(threads_spawn_process(&ctx, pid, 50, 0) == 0);
    }
    threads_wait_idle(&ctx);
    assert(pool_validate(&ctx.pool));

    /* Step 3: S-12 duplicate PID guard */
    assert(proc_add(&ctx.processes, 101, 64) == -2);

    /* Step 4: S-02 policy check on L2 */
    static const Policy pols[3] = { FIRST_FIT, BEST_FIT, WORST_FIT };
    static const int expected_starts[3] = { 150, 990, 1330 };
    for (int i = 0; i < 3; i++) {
        MemoryPool tmp;
        assert(pool_init(&tmp, 1930, pols[i]) == 0);
        assert(pool_load_scenario(&tmp, "L2") == 0);
        pool_set_policy(&tmp, pols[i]);
        AllocFailReason r = ALLOC_OK;
        assert(pool_alloc(&tmp, 5, 212, &r) == expected_starts[i]);
        assert(r == ALLOC_OK);
        assert(pool_validate(&tmp));
        pool_destroy(&tmp);
    }

    /* Step 5: S-08 safe race check */
    assert(pool_load_scenario(&ctx.pool, "L7") == 0);
    pool_set_unsafe(&ctx.pool, 0);
    assert(pool_run_race_demo(&ctx.pool, 4, 200, 0) == 0);
    assert(pool_validate(&ctx.pool));

    /* Step 6: S-04 L3-both coalescing */
    assert(pool_load_scenario(&ctx.pool, "L3-both") == 0);
    assert(pool_free_ex(&ctx.pool, 2) == 1);
    assert(pool_validate(&ctx.pool));

    /* Step 7: S-03 L4 fragmentation failure */
    assert(pool_load_scenario(&ctx.pool, "L4") == 0);
    assert(pool_alloc(&ctx.pool, 9, 250, &reason) == -1);
    assert(reason == ALLOC_FAIL_FRAGMENTED);

    /* Step 8: S-05 compaction + retry */
    assert(pool_compact_ex(&ctx.pool) > 0);
    assert(pool_alloc(&ctx.pool, 9, 250, &reason) >= 0);
    assert(reason == ALLOC_OK);
    assert(pool_validate(&ctx.pool));

    /* Step 9: S-13 seeded compare */
    CompareResult cmp;
    assert(pool_run_compare(42u, 50, 1000, 0, &cmp) == 0);

    event_bus_shutdown(&ctx.events);
    threads_stop_allocator(&ctx);
    event_bus_destroy(&ctx.events);
    proc_table_destroy(&ctx.processes);
    queue_destroy(&ctx.queue);
    pool_destroy(&ctx.pool);

    printf("PASS: test_s15_full_demo_regression\n");
}

int main(void) {
    test_s13_deterministic_same_seed();
    test_s13_auto_compact_and_validation();
    test_s15_full_demo_regression();
    printf("All Phase 7 compare & demo tests passed.\n");
    return 0;
}
