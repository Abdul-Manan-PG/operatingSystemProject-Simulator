#include "memsim.h"

#include <string.h>

/* Phase 0 skeleton — full PID lifecycle implemented in Phase 3 (F3).
 * Owner: Abdul Manan. */

int proc_table_init(ProcessTable *pt) {
    if (pt == NULL) {
        return -1;
    }
    memset(pt, 0, sizeof(*pt));
    if (pthread_mutex_init(&pt->lock, NULL) != 0) {
        return -1;
    }
    return 0;
}

void proc_table_destroy(ProcessTable *pt) {
    if (pt == NULL) {
        return;
    }
    (void)pthread_mutex_destroy(&pt->lock);
}

int proc_add(ProcessTable *pt, int pid, int size) {
    (void)pt;
    (void)pid;
    (void)size;
    return -1;
}

int proc_find(ProcessTable *pt, int pid, ProcessInfo *out) {
    (void)pt;
    (void)pid;
    (void)out;
    return -1;
}

int proc_terminate(ProcessTable *pt, int pid) {
    (void)pt;
    (void)pid;
    return -1;
}

int proc_snapshot_copy(ProcessTable *pt, SnapshotProcess *out, int max_out) {
    if (pt == NULL || out == NULL || max_out <= 0) {
        return 0;
    }

    int copied = 0;
    if (pthread_mutex_lock(&pt->lock) == 0) {
        for (int i = 0; i < MAX_PROCESSES && copied < max_out; i++) {
            if (!pt->items[i].active) {
                continue;
            }
            out[copied].pid   = pt->items[i].pid;
            out[copied].size  = pt->items[i].size;
            out[copied].state = pt->items[i].state;
            out[copied].start = pt->items[i].start;
            copied++;
        }
        (void)pthread_mutex_unlock(&pt->lock);
    }

    return copied;
}
