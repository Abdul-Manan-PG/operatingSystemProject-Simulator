#include "memsim.h"

#include <string.h>

/* Phase 3 (F3 Process Management): thread-safe PID lifecycle table.
 * All public functions protect `pt->items` and `pt->count` with `pt->lock`
 * and never hold `pool->lock` and `pt->lock` simultaneously (R-C11). */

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
    if (pt == NULL || pid <= 0 || size <= 0) {
        return -1;
    }
    if (pthread_mutex_lock(&pt->lock) != 0) {
        return -1;
    }

    int reuse_idx = -1;
    int free_idx = -1;
    for (int i = 0; i < MAX_PROCESSES; i++) {
        if (pt->items[i].active) {
            if (pt->items[i].pid == pid) {
                if (pt->items[i].state != PROC_TERMINATED) {
                    (void)pthread_mutex_unlock(&pt->lock);
                    return -2; /* duplicate active PID (409 CONFLICT) */
                }
                reuse_idx = i;
            }
        } else if (free_idx < 0) {
            free_idx = i;
        }
    }

    int idx = (reuse_idx >= 0) ? reuse_idx : free_idx;
    if (idx < 0) {
        (void)pthread_mutex_unlock(&pt->lock);
        return -1; /* table full */
    }

    bool was_active = (pt->items[idx].active != 0);
    pt->items[idx].pid    = pid;
    pt->items[idx].size   = size;
    pt->items[idx].start  = -1;
    pt->items[idx].state  = PROC_WAITING;
    pt->items[idx].active = 1;
    if (!was_active) {
        pt->count++;
    }

    (void)pthread_mutex_unlock(&pt->lock);
    return 0;
}

int proc_set_running(ProcessTable *pt, int pid, int start) {
    if (pt == NULL || pid <= 0 || start < 0) {
        return -1;
    }
    if (pthread_mutex_lock(&pt->lock) != 0) {
        return -1;
    }

    int rc = -1;
    for (int i = 0; i < MAX_PROCESSES; i++) {
        if (pt->items[i].active &&
            pt->items[i].pid == pid &&
            pt->items[i].state != PROC_TERMINATED) {
            pt->items[i].state = PROC_RUNNING;
            pt->items[i].start = start;
            rc = 0;
            break;
        }
    }

    (void)pthread_mutex_unlock(&pt->lock);
    return rc;
}

int proc_remove(ProcessTable *pt, int pid) {
    if (pt == NULL || pid <= 0) {
        return -1;
    }
    if (pthread_mutex_lock(&pt->lock) != 0) {
        return -1;
    }

    int rc = -1;
    for (int i = 0; i < MAX_PROCESSES; i++) {
        if (pt->items[i].active && pt->items[i].pid == pid) {
            pt->items[i].active = 0;
            pt->items[i].pid    = 0;
            pt->items[i].size   = 0;
            pt->items[i].start  = -1;
            pt->items[i].state  = PROC_TERMINATED;
            if (pt->count > 0) {
                pt->count--;
            }
            rc = 0;
            break;
        }
    }

    (void)pthread_mutex_unlock(&pt->lock);
    return rc;
}

int proc_find(ProcessTable *pt, int pid, ProcessInfo *out) {
    if (pt == NULL || pid <= 0) {
        return -1;
    }
    if (pthread_mutex_lock(&pt->lock) != 0) {
        return -1;
    }

    int rc = -1;
    for (int i = 0; i < MAX_PROCESSES; i++) {
        if (pt->items[i].active && pt->items[i].pid == pid) {
            if (out != NULL) {
                *out = pt->items[i];
            }
            rc = 0;
            break;
        }
    }

    (void)pthread_mutex_unlock(&pt->lock);
    return rc;
}

int proc_terminate(ProcessTable *pt, int pid) {
    if (pt == NULL || pid <= 0) {
        return -1;
    }
    if (pthread_mutex_lock(&pt->lock) != 0) {
        return -1;
    }

    int rc = -1;
    for (int i = 0; i < MAX_PROCESSES; i++) {
        if (pt->items[i].active &&
            pt->items[i].pid == pid &&
            pt->items[i].state != PROC_TERMINATED) {
            pt->items[i].state = PROC_TERMINATED;
            pt->items[i].start = -1;
            rc = 0;
            break;
        }
    }

    (void)pthread_mutex_unlock(&pt->lock);
    return rc;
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

void proc_table_sync_from_pool(ProcessTable *pt, MemoryPool *p) {
    if (pt == NULL || p == NULL) {
        return;
    }

    /* Copy USED blocks under pool->lock, then release before taking pt->lock (R-C11). */
    SnapshotBlock tmp[MAX_PROCESSES];
    int count = 0;

    if (pthread_mutex_lock(&p->lock) == 0) {
        for (const Block *cur = p->head;
             cur != NULL && count < MAX_PROCESSES;
             cur = cur->next) {
            if (cur->state != BLOCK_USED || cur->pid <= 0) {
                continue;
            }
            tmp[count].id    = cur->id;
            tmp[count].start = cur->start;
            tmp[count].size  = cur->size;
            tmp[count].state = cur->state;
            tmp[count].pid   = cur->pid;
            count++;
        }
        (void)pthread_mutex_unlock(&p->lock);
    }

    if (pthread_mutex_lock(&pt->lock) != 0) {
        return;
    }

    memset(pt->items, 0, sizeof(pt->items));
    pt->count = 0;

    for (int i = 0; i < count; i++) {
        int existing = -1;
        for (int j = 0; j < pt->count; j++) {
            if (pt->items[j].pid == tmp[i].pid) {
                existing = j;
                break;
            }
        }
        if (existing >= 0) {
            pt->items[existing].size += tmp[i].size;
        } else if (pt->count < MAX_PROCESSES) {
            ProcessInfo *info = &pt->items[pt->count++];
            info->pid    = tmp[i].pid;
            info->size   = tmp[i].size;
            info->start  = tmp[i].start;
            info->state  = PROC_RUNNING;
            info->active = 1;
        }
    }

    (void)pthread_mutex_unlock(&pt->lock);
}

void proc_table_refresh_addresses(ProcessTable *pt, MemoryPool *p) {
    if (pt == NULL || p == NULL) {
        return;
    }

    /* Copy USED (pid, start) pairs under pool->lock, then release before pt->lock (R-C11). */
    SnapshotBlock tmp[MAX_PROCESSES];
    int count = 0;

    if (pthread_mutex_lock(&p->lock) == 0) {
        for (const Block *cur = p->head;
             cur != NULL && count < MAX_PROCESSES;
             cur = cur->next) {
            if (cur->state != BLOCK_USED || cur->pid <= 0) {
                continue;
            }
            tmp[count].id    = cur->id;
            tmp[count].start = cur->start;
            tmp[count].size  = cur->size;
            tmp[count].state = cur->state;
            tmp[count].pid   = cur->pid;
            count++;
        }
        (void)pthread_mutex_unlock(&p->lock);
    }

    if (pthread_mutex_lock(&pt->lock) != 0) {
        return;
    }

    for (int i = 0; i < MAX_PROCESSES; i++) {
        if (!pt->items[i].active || pt->items[i].state != PROC_RUNNING) {
            continue;
        }
        int best_start = -1;
        for (int j = 0; j < count; j++) {
            if (tmp[j].pid == pt->items[i].pid) {
                if (best_start < 0 || tmp[j].start < best_start) {
                    best_start = tmp[j].start;
                }
            }
        }
        if (best_start >= 0) {
            pt->items[i].start = best_start;
        }
    }

    (void)pthread_mutex_unlock(&pt->lock);
}
