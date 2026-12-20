#include "memsim.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_pool_init_s01(void) {
    MemoryPool pool;
    assert(pool_init(&pool, 1000, FIRST_FIT) == 0);
    assert(pool_validate(&pool));
    assert(pool.head != NULL);
    assert(pool.head->id == 1);
    assert(pool.head->start == 0);
    assert(pool.head->size == 1000);
    assert(pool.head->state == BLOCK_FREE);
    assert(pool.head->pid == 0);
    assert(pool.head->next == NULL);
    assert(pool.head->prev == NULL);

    PoolStats stats;
    stats_compute(&pool, &stats);
    assert(stats.used == 0);
    assert(stats.free == 1000);
    assert(stats.free_blocks == 1);
    assert(stats.largest_free == 1000);
    assert(stats.ext_frag >= -1e-9 && stats.ext_frag <= 1e-9);
    assert(stats.alloc_ok == 0);
    assert(stats.alloc_fail == 0);
    assert(stats.compactions == 0);

    pool_set_policy(&pool, BEST_FIT);
    assert(pool.policy == BEST_FIT);
    assert(strcmp(policy_to_string(pool.policy), "BEST_FIT") == 0);

    pool_set_unsafe(&pool, 1);
    assert(pool.unsafe_mode == 1);
    pool_set_unsafe(&pool, 0);
    assert(pool.unsafe_mode == 0);

    pool_destroy(&pool);
    printf("PASS: test_pool_init_s01\n");
}

static void test_queue_init_and_stats(void) {
    RequestQueue q;
    assert(queue_init(&q) == 0);

    QueueStats qs;
    queue_get_stats(&q, &qs);
    assert(qs.capacity == QUEUE_CAP);
    assert(qs.empty == QUEUE_CAP);
    assert(qs.full == 0);
    assert(qs.depth == 0);

    Request r;
    r.pid = 101;
    r.size = 128;
    r.type = REQ_ALLOC;
    queue_put(&q, r);

    queue_get_stats(&q, &qs);
    assert(qs.empty == QUEUE_CAP - 1);
    assert(qs.full == 1);
    assert(qs.depth == 1);

    Request out = queue_get(&q);
    assert(out.pid == 101);
    assert(out.size == 128);
    assert(out.type == REQ_ALLOC);

    queue_destroy(&q);
    printf("PASS: test_queue_init_and_stats\n");
}

static void test_event_bus_and_snapshot(void) {
    volatile sig_atomic_t stop = 0;
    SimContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.stop_flag = &stop;

    assert(pool_init(&ctx.pool, 1000, FIRST_FIT) == 0);
    assert(queue_init(&ctx.queue) == 0);
    assert(proc_table_init(&ctx.processes) == 0);
    assert(event_bus_init(&ctx.events) == 0);

    emit_event(&ctx.events, EV_REQUEST_CREATED, 101, "{\"pid\":101,\"size\":200}");
    emit_event(&ctx.events, EV_FIT_SCAN, 101, "{\"blockId\":1,\"start\":0,\"size\":1000,\"fits\":true}");
    emit_event(&ctx.events, EV_FIT_CHOSEN, 101, "{\"blockId\":1,\"policy\":\"FIRST_FIT\"}");

    assert(event_bus_current_seq(&ctx.events) == 3);
    assert(event_type_kind(EV_FIT_SCAN) == EVENT_DECORATIVE);
    assert(event_type_kind(EV_FIT_CHOSEN) == EVENT_STATE);

    Snapshot snap;
    pool_snapshot(&ctx, &snap);
    assert(snap.total == 1000);
    assert(snap.block_count == 1);
    assert(snap.blocks[0].id == 1);
    assert(snap.blocks[0].state == BLOCK_FREE);
    assert(snap.queue.capacity == QUEUE_CAP);
    assert(snap.seq == 3);
    assert(snap.mode == MODE_PLAY);

    SimEvent drained[4];
    int n = event_bus_drain(&ctx.events, drained, 4);
    assert(n == 3);
    assert(drained[0].seq == 1 && drained[0].type == EV_REQUEST_CREATED);
    assert(drained[1].seq == 2 && drained[1].type == EV_FIT_SCAN);
    assert(drained[2].seq == 3 && drained[2].type == EV_FIT_CHOSEN);

    event_bus_set_mode(&ctx.events, MODE_FAST);
    pace(&ctx.events); /* must return immediately */

    event_bus_destroy(&ctx.events);
    proc_table_destroy(&ctx.processes);
    queue_destroy(&ctx.queue);
    pool_destroy(&ctx.pool);
    printf("PASS: test_event_bus_and_snapshot\n");
}

int main(void) {
    test_pool_init_s01();
    test_queue_init_and_stats();
    test_event_bus_and_snapshot();
    printf("All Phase 0 foundation tests passed.\n");
    return 0;
}
