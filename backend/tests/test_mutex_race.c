#include "memsim.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_s08_safe_100_runs(void) {
    for (int run = 0; run < 100; run++) {
        MemoryPool pool;
        EventBus bus;
        assert(event_bus_init(&bus) == 0);
        assert(pool_init(&pool, 1000, FIRST_FIT) == 0);
        pool_set_event_bus(&pool, &bus);

        /* Safe mode: 8 threads contending simultaneously on pool->lock. */
        int violations = pool_run_race_demo(&pool, 8, 50, 0);
        assert(violations == 0);
        assert(pool_validate(&pool));

        SimEvent evs[64];
        int n = event_bus_drain(&bus, evs, 64);
        for (int i = 0; i < n; i++) {
            assert(evs[i].type != EV_RACE_DETECTED);
        }

        pool_destroy(&pool);
        event_bus_destroy(&bus);
    }
    printf("PASS: test_s08_safe_100_runs (100/100 runs consistent)\n");
}

#if !defined(__SANITIZE_THREAD__)
static void test_s08_unsafe_reproducible(void) {
    int detected_runs = 0;
    const int total_runs = 20;

    for (int run = 0; run < total_runs; run++) {
        MemoryPool pool;
        EventBus bus;
        assert(event_bus_init(&bus) == 0);
        assert(pool_init(&pool, 1000, FIRST_FIT) == 0);
        pool_set_event_bus(&pool, &bus);
        pool_set_unsafe(&pool, 1);

        int violations = pool_run_race_demo(&pool, 4, 200, 1);
        SimEvent evs[64];
        int n = event_bus_drain(&bus, evs, 64);
        bool saw_race = false;
        for (int i = 0; i < n; i++) {
            if (evs[i].type == EV_RACE_DETECTED) {
                saw_race = true;
            }
        }
        if (violations > 0 && saw_race) {
            detected_runs++;
        }

        pool_destroy(&pool);
        event_bus_destroy(&bus);
    }

    assert(detected_runs >= 19); /* >= 95% reliability */
    printf("PASS: test_s08_unsafe_reproducible (%d/%d runs detected race)\n",
           detected_runs, total_runs);
}
#endif

static void test_s09_compaction_under_load(void) {
    SimContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    assert(pool_init(&ctx.pool, 1000, FIRST_FIT) == 0);
    assert(queue_init_cap(&ctx.queue, 4) == 0);
    assert(proc_table_init(&ctx.processes) == 0);
    assert(event_bus_init(&ctx.events) == 0);
    event_bus_set_mode(&ctx.events, MODE_FAST);
    pool_set_event_bus(&ctx.pool, &ctx.events);
    queue_set_event_bus(&ctx.queue, &ctx.events);

    /* Start from fragmented S-03 pool (4 x 150 KB holes). */
    assert(pool_load_scenario(&ctx.pool, "L4") == 0);
    proc_table_sync_from_pool(&ctx.processes, &ctx.pool);
    assert(threads_start_allocator(&ctx) == 0);

    for (int i = 0; i < 6; i++) {
        int pid = 501 + i;
        assert(proc_add(&ctx.processes, pid, 80) == 0);
        assert(threads_spawn_process(&ctx, pid, 80, 0) == 0);
    }

    /* Compact concurrently while producers and allocator are active. */
    for (int c = 0; c < 5; c++) {
        int moved = pool_compact_ex(&ctx.pool);
        assert(moved >= 0);
    }

    threads_wait_idle(&ctx);

    assert(pthread_mutex_lock(&ctx.pool.lock) == 0);
    assert(pool_validate(&ctx.pool));
    PoolStats st;
    stats_compute(&ctx.pool, &st);
    assert(st.used + st.free == ctx.pool.total_size);
    (void)pthread_mutex_unlock(&ctx.pool.lock);

    threads_stop_allocator(&ctx);
    event_bus_destroy(&ctx.events);
    proc_table_destroy(&ctx.processes);
    queue_destroy(&ctx.queue);
    pool_destroy(&ctx.pool);
    printf("PASS: test_s09_compaction_under_load\n");
}

int main(void) {
    test_s08_safe_100_runs();
#if !defined(__SANITIZE_THREAD__)
    test_s08_unsafe_reproducible();
#else
    printf("SKIP: test_s08_unsafe_reproducible (TSan build, intentional race)\n");
#endif
    test_s09_compaction_under_load();
    printf("All Phase 6 mutex & race tests passed.\n");
    return 0;
}
