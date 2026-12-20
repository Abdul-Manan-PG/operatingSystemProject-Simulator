#include "memsim.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static void msleep(int ms) {
    struct timespec req;
    req.tv_sec = ms / 1000;
    req.tv_nsec = (long)(ms % 1000) * 1000000L;
    (void)nanosleep(&req, NULL);
}

static void init_sim(SimContext *ctx, int pool_size, int q_cap, PlaybackMode mode) {
    memset(ctx, 0, sizeof(*ctx));
    assert(pool_init(&ctx->pool, pool_size, FIRST_FIT) == 0);
    assert(queue_init_cap(&ctx->queue, q_cap) == 0);
    assert(proc_table_init(&ctx->processes) == 0);
    assert(event_bus_init(&ctx->events) == 0);
    event_bus_set_mode(&ctx->events, mode);
    pool_set_event_bus(&ctx->pool, &ctx->events);
    queue_set_event_bus(&ctx->queue, &ctx->events);
    assert(threads_start_allocator(ctx) == 0);
}

static void teardown_sim(SimContext *ctx) {
    threads_stop_allocator(ctx);
    event_bus_destroy(&ctx->events);
    proc_table_destroy(&ctx->processes);
    queue_destroy(&ctx->queue);
    pool_destroy(&ctx->pool);
}

static void test_s07_100_runs(void) {
    for (int run = 0; run < 100; run++) {
        SimContext ctx;
        init_sim(&ctx, 1000, 3, MODE_FAST);

        for (int pid = 1; pid <= 5; pid++) {
            assert(proc_add(&ctx.processes, pid, 100) == 0);
            assert(threads_spawn_process(&ctx, pid, 100, 0) == 0);
        }

        threads_wait_idle(&ctx);

        Snapshot snap;
        pool_snapshot(&ctx, &snap);
        assert(snap.stats.alloc_ok == 5);
        assert(snap.stats.used == 500);
        assert(snap.stats.free == 500);
        assert(snap.queue.depth == 0);
        assert(pthread_mutex_lock(&ctx.pool.lock) == 0);
        assert(pool_validate(&ctx.pool));
        (void)pthread_mutex_unlock(&ctx.pool.lock);

        for (int pid = 1; pid <= 5; pid++) {
            ProcessInfo info;
            assert(proc_find(&ctx.processes, pid, &info) == 0);
            assert(info.state == PROC_RUNNING);
            assert(info.start >= 0);
        }

        teardown_sim(&ctx);
    }
    printf("PASS: test_s07_100_runs (100 consecutive runs)\n");
}

static void test_capacity_1_high_contention(void) {
    SimContext ctx;
    init_sim(&ctx, 1000, 1, MODE_FAST);

    for (int pid = 1; pid <= 12; pid++) {
        assert(proc_add(&ctx.processes, pid, 50) == 0);
        assert(threads_spawn_process(&ctx, pid, 50, 0) == 0);
    }

    threads_wait_idle(&ctx);

    Snapshot snap;
    pool_snapshot(&ctx, &snap);
    assert(snap.stats.alloc_ok == 12);
    assert(snap.stats.used == 600);
    assert(snap.stats.free == 400);
    assert(pthread_mutex_lock(&ctx.pool.lock) == 0);
    assert(pool_validate(&ctx.pool));
    (void)pthread_mutex_unlock(&ctx.pool.lock);

    teardown_sim(&ctx);
    printf("PASS: test_capacity_1_high_contention (cap=1, 12 producers)\n");
}

static void test_s10_clean_shutdown_under_load(void) {
    SimContext ctx;
    init_sim(&ctx, 1000, 2, MODE_STEP);

    for (int pid = 1; pid <= 8; pid++) {
        assert(proc_add(&ctx.processes, pid, 50) == 0);
        assert(threads_spawn_process(&ctx, pid, 50, 500) == 0);
    }

    /* Let producers block on empty semaphore and consumer block on step_sem. */
    msleep(40);

    /* Ordered shutdown must wake every blocked thread and join cleanly. */
    teardown_sim(&ctx);
    printf("PASS: test_s10_clean_shutdown_under_load\n");
}

static void test_step_mode_exact_advance(void) {
    SimContext ctx;
    init_sim(&ctx, 1000, 3, MODE_STEP);

    for (int pid = 1; pid <= 3; pid++) {
        assert(proc_add(&ctx.processes, pid, 100) == 0);
        assert(threads_spawn_process(&ctx, pid, 100, 0) == 0);
    }

    /* First allocation runs then blocks in pace() under MODE_STEP. */
    msleep(40);
    Snapshot snap;
    pool_snapshot(&ctx, &snap);
    assert(snap.stats.alloc_ok == 1);

    /* Step once -> exactly 2 completed. */
    event_bus_step(&ctx.events);
    msleep(30);
    pool_snapshot(&ctx, &snap);
    assert(snap.stats.alloc_ok == 2);

    /* Step once -> exactly 3 completed. */
    event_bus_step(&ctx.events);
    msleep(30);
    pool_snapshot(&ctx, &snap);
    assert(snap.stats.alloc_ok == 3);

    teardown_sim(&ctx);
    printf("PASS: test_step_mode_exact_advance\n");
}

int main(void) {
    test_s07_100_runs();
    test_capacity_1_high_contention();
    test_s10_clean_shutdown_under_load();
    test_step_mode_exact_advance();
    printf("All Phase 5 concurrency tests passed.\n");
    return 0;
}
