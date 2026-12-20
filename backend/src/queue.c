#include "memsim.h"

#include <errno.h>
#include <string.h>

/* Phase 0 skeleton — full producer-consumer wiring completed in Phase 5 (F5).
 * Owner: Ali Hussnain. */

static void sem_wait_retry(sem_t *s) {
    while (sem_wait(s) == -1 && errno == EINTR) {
        /* Retry on signal interruption. */
    }
}

int queue_init(RequestQueue *q) {
    if (q == NULL) {
        return -1;
    }

    memset(q, 0, sizeof(*q));

    if (sem_init(&q->empty, 0, QUEUE_CAP) != 0) {
        return -1;
    }
    if (sem_init(&q->full, 0, 0) != 0) {
        (void)sem_destroy(&q->empty);
        return -1;
    }
    if (pthread_mutex_init(&q->mutex, NULL) != 0) {
        (void)sem_destroy(&q->full);
        (void)sem_destroy(&q->empty);
        return -1;
    }

    return 0;
}

void queue_destroy(RequestQueue *q) {
    if (q == NULL) {
        return;
    }
    (void)pthread_mutex_destroy(&q->mutex);
    (void)sem_destroy(&q->full);
    (void)sem_destroy(&q->empty);
}

void queue_put(RequestQueue *q, Request r) {
    if (q == NULL) {
        return;
    }
    /* R-C13: sem_wait(empty) -> lock -> write -> unlock -> sem_post(full) */
    sem_wait_retry(&q->empty);
    if (pthread_mutex_lock(&q->mutex) == 0) {
        q->buf[q->in] = r;
        q->in = (q->in + 1) % QUEUE_CAP;
        (void)pthread_mutex_unlock(&q->mutex);
    }
    (void)sem_post(&q->full);
}

Request queue_get(RequestQueue *q) {
    Request r;
    memset(&r, 0, sizeof(r));
    r.type = REQ_STOP;
    if (q == NULL) {
        return r;
    }
    /* R-C13: sem_wait(full) -> lock -> read -> unlock -> sem_post(empty) */
    sem_wait_retry(&q->full);
    if (pthread_mutex_lock(&q->mutex) == 0) {
        r = q->buf[q->out];
        q->out = (q->out + 1) % QUEUE_CAP;
        (void)pthread_mutex_unlock(&q->mutex);
    }
    (void)sem_post(&q->empty);
    return r;
}

void queue_get_stats(RequestQueue *q, QueueStats *out) {
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->capacity = QUEUE_CAP;
    if (q == NULL) {
        return;
    }

    int empty_val = 0;
    int full_val = 0;
    (void)sem_getvalue(&q->empty, &empty_val);
    (void)sem_getvalue(&q->full, &full_val);

    if (empty_val < 0) {
        empty_val = 0;
    }
    if (full_val < 0) {
        full_val = 0;
    }

    out->empty = empty_val;
    out->full  = full_val;
    out->depth = full_val;
}
