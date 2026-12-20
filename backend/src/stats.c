#include "memsim.h"

#include <string.h>

void stats_compute(const MemoryPool *p, PoolStats *out) {
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    if (p == NULL) {
        return;
    }

    int used = 0;
    int free_total = 0;
    int free_blocks = 0;
    int largest_free = 0;

    for (const Block *cur = p->head; cur != NULL; cur = cur->next) {
        if (cur->state == BLOCK_USED) {
            used += cur->size;
        } else {
            free_total += cur->size;
            free_blocks++;
            if (cur->size > largest_free) {
                largest_free = cur->size;
            }
        }
    }

    out->used         = used;
    out->free         = free_total;
    out->free_blocks  = free_blocks;
    out->largest_free = largest_free;
    out->ext_frag     = (free_total == 0)
                            ? 0.0
                            : (1.0 - (double)largest_free / (double)free_total);
    out->alloc_ok     = p->alloc_ok;
    out->alloc_fail   = p->alloc_fail;
    out->compactions  = p->compactions;
}
