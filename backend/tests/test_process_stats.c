#include "memsim.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_s03_fragmentation_75(void) {
    MemoryPool pool;
    ProcessTable pt;
    EventBus bus;
    assert(event_bus_init(&bus) == 0);
    assert(proc_table_init(&pt) == 0);
    assert(pool_init(&pool, 1000, FIRST_FIT) == 0);
    pool_set_event_bus(&pool, &bus);

    assert(pool_load_scenario(&pool, "L4") == 0);
    proc_table_sync_from_pool(&pt, &pool);
    assert(pool_validate(&pool));

    PoolStats st;
    stats_compute(&pool, &st);
    assert(st.used == 400);
    assert(st.free == 600);
    assert(st.free_blocks == 4);
    assert(st.largest_free == 150);
    assert(st.ext_frag >= 0.749999 && st.ext_frag <= 0.750001);
    assert(st.used + st.free == pool.total_size);

    /* Four synced running processes P1..P4 */
    SnapshotProcess procs[16];
    assert(proc_snapshot_copy(&pt, procs, 16) == 4);

    /* P9 requests 300 KB -> must fail with FRAGMENTED (total free 600 >= 300, largest 150). */
    assert(proc_add(&pt, 9, 300) == 0);
    AllocFailReason reason = ALLOC_OK;
    assert(pool_alloc(&pool, 9, 300, &reason) == -1);
    assert(reason == ALLOC_FAIL_FRAGMENTED);
    assert(proc_remove(&pt, 9) == 0);

    stats_compute(&pool, &st);
    assert(st.alloc_fail == 1);
    assert(st.used + st.free == pool.total_size);

    SimEvent evs[16];
    int n = event_bus_drain(&bus, evs, 16);
    bool saw_failed = false;
    for (int i = 0; i < n; i++) {
        if (evs[i].type == EV_ALLOC_FAILED) {
            saw_failed = true;
            assert(strstr(evs[i].data, "\"reason\":\"FRAGMENTED\"") != NULL);
            assert(strstr(evs[i].data, "\"totalFree\":600") != NULL);
            assert(strstr(evs[i].data, "\"largest\":150") != NULL);
        }
    }
    assert(saw_failed);

    pool_destroy(&pool);
    proc_table_destroy(&pt);
    event_bus_destroy(&bus);
    printf("PASS: test_s03_fragmentation_75\n");
}

static void test_fragmentation_edge_cases(void) {
    MemoryPool pool;
    PoolStats st;
    AllocFailReason reason = ALLOC_OK;

    /* Single free block -> extFrag = 0.0 */
    assert(pool_init(&pool, 1000, FIRST_FIT) == 0);
    stats_compute(&pool, &st);
    assert(st.ext_frag >= -1e-9 && st.ext_frag <= 1e-9);

    /* Completely full pool (free == 0) -> extFrag = 0.0 (no divide-by-zero) */
    assert(pool_alloc(&pool, 1, 1000, &reason) == 0);
    stats_compute(&pool, &st);
    assert(st.free == 0 && st.free_blocks == 0 && st.largest_free == 0);
    assert(st.ext_frag >= -1e-9 && st.ext_frag <= 1e-9);

    /* Two equal 250 KB free holes (500 KB total free) -> extFrag = 0.5 */
    assert(pool_load_scenario(&pool, "L1") == 0);
    assert(pool_alloc(&pool, 1, 250, &reason) == 0);
    assert(pool_alloc(&pool, 2, 250, &reason) == 250);
    assert(pool_alloc(&pool, 3, 250, &reason) == 500);
    assert(pool_alloc(&pool, 4, 250, &reason) == 750);
    assert(pool_free_ex(&pool, 1) == 1);
    assert(pool_free_ex(&pool, 3) == 1);
    stats_compute(&pool, &st);
    assert(st.free == 500 && st.largest_free == 250 && st.free_blocks == 2);
    assert(st.ext_frag >= 0.499999 && st.ext_frag <= 0.500001);

    pool_destroy(&pool);
    printf("PASS: test_fragmentation_edge_cases\n");
}

static void test_s11_process_lifecycle(void) {
    MemoryPool pool;
    ProcessTable pt;
    assert(proc_table_init(&pt) == 0);
    assert(pool_init(&pool, 1000, FIRST_FIT) == 0);

    AllocFailReason reason = ALLOC_OK;

    /* Create PIDs 101, 102, 103 */
    assert(proc_add(&pt, 101, 150) == 0);
    int s1 = pool_alloc(&pool, 101, 150, &reason);
    assert(s1 == 0 && proc_set_running(&pt, 101, s1) == 0);

    assert(proc_add(&pt, 102, 200) == 0);
    int s2 = pool_alloc(&pool, 102, 200, &reason);
    assert(s2 == 150 && proc_set_running(&pt, 102, s2) == 0);

    assert(proc_add(&pt, 103, 100) == 0);
    int s3 = pool_alloc(&pool, 103, 100, &reason);
    assert(s3 == 350 && proc_set_running(&pt, 103, s3) == 0);

    /* Duplicate active PID rejected with -2 (maps to HTTP 409 CONFLICT). */
    assert(proc_add(&pt, 101, 50) == -2);

    /* List processes */
    SnapshotProcess list[8];
    assert(proc_snapshot_copy(&pt, list, 8) == 3);
    assert(list[0].pid == 101 && list[0].start == 0 && list[0].state == PROC_RUNNING);
    assert(list[1].pid == 102 && list[1].start == 150 && list[1].state == PROC_RUNNING);
    assert(list[2].pid == 103 && list[2].start == 350 && list[2].state == PROC_RUNNING);

    /* Terminate PID 102 */
    assert(pool_free_ex(&pool, 102) == 1);
    assert(proc_terminate(&pt, 102) == 0);
    assert(pool_validate(&pool));

    ProcessInfo info;
    assert(proc_find(&pt, 102, &info) == 0);
    assert(info.state == PROC_TERMINATED && info.start == -1);

    /* Terminate unknown PID 999 -> changes nothing */
    assert(pool_free_ex(&pool, 999) == 0);
    assert(proc_terminate(&pt, 999) == -1);
    assert(pool_validate(&pool));

    /* Failed allocation cleanup allows retry with same PID */
    assert(proc_add(&pt, 200, 900) == 0);
    assert(pool_alloc(&pool, 200, 900, &reason) == -1);
    assert(proc_remove(&pt, 200) == 0);
    assert(proc_add(&pt, 200, 200) == 0);
    assert(pool_alloc(&pool, 200, 200, &reason) >= 0);

    pool_destroy(&pool);
    proc_table_destroy(&pt);
    printf("PASS: test_s11_process_lifecycle\n");
}

static void test_s12_mixed_workload_invariants(void) {
    MemoryPool pool;
    ProcessTable pt;
    PoolStats st;
    AllocFailReason reason = ALLOC_OK;
    assert(proc_table_init(&pt) == 0);
    assert(pool_init(&pool, 1000, FIRST_FIT) == 0);

    const int sizes[6] = { 120, 80, 200, 150, 90, 110 };
    for (int i = 0; i < 6; i++) {
        int pid = 300 + i;
        assert(proc_add(&pt, pid, sizes[i]) == 0);
        int start = pool_alloc(&pool, pid, sizes[i], &reason);
        assert(start >= 0);
        assert(proc_set_running(&pt, pid, start) == 0);

        stats_compute(&pool, &st);
        assert(st.used + st.free == pool.total_size);
        assert(pool_validate(&pool));
    }

    assert(pool_free_ex(&pool, 301) == 1 && proc_terminate(&pt, 301) == 0);
    assert(pool_free_ex(&pool, 303) == 1 && proc_terminate(&pt, 303) == 0);
    stats_compute(&pool, &st);
    assert(st.used + st.free == pool.total_size);
    assert(pool_validate(&pool));

    /* Sync rebuild preserves only currently USED blocks. */
    proc_table_sync_from_pool(&pt, &pool);
    SnapshotProcess list[16];
    assert(proc_snapshot_copy(&pt, list, 16) == 4);

    pool_destroy(&pool);
    proc_table_destroy(&pt);
    printf("PASS: test_s12_mixed_workload_invariants\n");
}

int main(void) {
    test_s03_fragmentation_75();
    test_fragmentation_edge_cases();
    test_s11_process_lifecycle();
    test_s12_mixed_workload_invariants();
    printf("All Phase 3 process & stats tests passed.\n");
    return 0;
}
