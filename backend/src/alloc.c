#include "memsim.h"

#include <stddef.h>

/* Phase 0 stub — implemented in Phase 1 (F1 Allocation, owner: Abdul Hanan). */

int pool_alloc(MemoryPool *p, int pid, int size, AllocFailReason *reason_out) {
    (void)p;
    (void)pid;
    (void)size;
    if (reason_out != NULL) {
        *reason_out = ALLOC_FAIL_INVALID;
    }
    return -1;
}
