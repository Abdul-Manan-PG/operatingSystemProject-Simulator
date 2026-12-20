#include "memsim.h"

/* Phase 0 stubs — implemented in Phase 2 (F2 Coalescing) and Phase 4 (F4 Compaction).
 * Owner: Saif ur Rehman. */

void pool_free(MemoryPool *p, int pid) {
    (void)p;
    (void)pid;
}

void pool_compact(MemoryPool *p) {
    (void)p;
}
