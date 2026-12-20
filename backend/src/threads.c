#include "memsim.h"

/* Phase 0 stubs — implemented in Phase 5 (F5) and Phase 6 (F6).
 * Owner: Ali Hussnain. */

int threads_start_allocator(SimContext *ctx) {
    (void)ctx;
    return 0;
}

void threads_stop_allocator(SimContext *ctx) {
    (void)ctx;
}

int threads_spawn_process(SimContext *ctx, int pid, int size, int hold_ms) {
    (void)ctx;
    (void)pid;
    (void)size;
    (void)hold_ms;
    return -1;
}
