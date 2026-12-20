#include "memsim.h"

#include "cJSON.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

/* Phase 5 (F5): bounded producer-consumer request queue with counting
 * semaphores (empty, full) and mutex (R-C12, R-C13). */

static void sem_wait_retry(sem_t *s) {
    while (sem_wait(s) == -1 && errno == EINTR) {
        /* Retry on signal interruption. */
    }
}

static void emit_json_event(EventBus *bus, EventType type, int pid, cJSON *obj) {
    if (obj == NULL) {
        return;
    }
    if (bus != NULL) {
        char *text = cJSON_PrintUnformatted(obj);
        if (text != NULL) {
            emit_event(bus, type, pid, text);
            cJSON_free(text);
        }
    }
    cJSON_Delete(obj);
}

static void emit_queue_op(EventBus *bus,
                          EventType type,
                          int pid,
                          int depth,
                          int empty,
                          int full) {
    if (bus == NULL) {
        return;
    }
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return;
    }
    cJSON_AddNumberToObject(obj, "pid", pid);
    cJSON_AddNumberToObject(obj, "depth", depth);
    cJSON_AddNumberToObject(obj, "empty", empty);
    cJSON_AddNumberToObject(obj, "full", full);
    emit_json_event(bus, type, pid, obj);
}

static void emit_sem_blocked(EventBus *bus,
                             const char *thread_name,
                             const char *sem_name,
                             int pid) {
    if (bus == NULL) {
        return;
    }
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return;
    }
    cJSON_AddStringToObject(obj, "thread", thread_name);
    cJSON_AddStringToObject(obj, "sem", sem_name);
    emit_json_event(bus, EV_SEM_WAIT_BLOCKED, pid, obj);
}

static void emit_sem_post(EventBus *bus,
                          const char *thread_name,
                          const char *sem_name,
                          int value,
                          int pid) {
    if (bus == NULL) {
        return;
    }
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return;
    }
    cJSON_AddStringToObject(obj, "thread", thread_name);
    cJSON_AddStringToObject(obj, "sem", sem_name);
    cJSON_AddNumberToObject(obj, "value", value);
    emit_json_event(bus, EV_SEM_POST, pid, obj);
}

int queue_init_cap(RequestQueue *q, int capacity) {
    if (q == NULL || capacity < 1 || capacity > QUEUE_CAP) {
        return -1;
    }

    memset(q, 0, sizeof(*q));
    q->capacity = capacity;

    if (sem_init(&q->empty, 0, (unsigned int)capacity) != 0) {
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

int queue_init(RequestQueue *q) {
    return queue_init_cap(q, QUEUE_CAP);
}

void queue_set_event_bus(RequestQueue *q, EventBus *bus) {
    if (q == NULL) {
        return;
    }
    if (pthread_mutex_lock(&q->mutex) == 0) {
        q->events = bus;
        (void)pthread_mutex_unlock(&q->mutex);
    }
}

int queue_reset_cap(RequestQueue *q, int capacity) {
    if (q == NULL || capacity < 1 || capacity > QUEUE_CAP) {
        return -1;
    }
    if (pthread_mutex_lock(&q->mutex) != 0) {
        return -1;
    }

    (void)sem_destroy(&q->full);
    (void)sem_destroy(&q->empty);

    q->in = 0;
    q->out = 0;
    q->depth = 0;
    q->shutdown = 0;
    q->capacity = capacity;

    int rc = 0;
    if (sem_init(&q->empty, 0, (unsigned int)capacity) != 0) {
        rc = -1;
    } else if (sem_init(&q->full, 0, 0) != 0) {
        (void)sem_destroy(&q->empty);
        rc = -1;
    }

    (void)pthread_mutex_unlock(&q->mutex);
    return rc;
}

void queue_destroy(RequestQueue *q) {
    if (q == NULL) {
        return;
    }
    (void)pthread_mutex_destroy(&q->mutex);
    (void)sem_destroy(&q->full);
    (void)sem_destroy(&q->empty);
}

void queue_signal_shutdown(RequestQueue *q) {
    if (q == NULL) {
        return;
    }
    if (pthread_mutex_lock(&q->mutex) == 0) {
        q->shutdown = 1;
        (void)pthread_mutex_unlock(&q->mutex);
    }
    /* Wake all producers potentially blocked on empty (R-C16). */
    for (int i = 0; i < MAX_PROCESSES; i++) {
        (void)sem_post(&q->empty);
    }
}

void queue_put_stop(RequestQueue *q) {
    if (q == NULL) {
        return;
    }
    Request stop;
    stop.pid = 0;
    stop.size = 0;
    stop.type = REQ_STOP;

    sem_wait_retry(&q->empty);
    if (pthread_mutex_lock(&q->mutex) == 0) {
        q->buf[q->in] = stop;
        q->in = (q->in + 1) % q->capacity;
        q->depth++;
        (void)pthread_mutex_unlock(&q->mutex);
    }
    (void)sem_post(&q->full);
}

void queue_put(RequestQueue *q, Request r) {
    if (q == NULL) {
        return;
    }

    char thread_name[24];
    (void)snprintf(thread_name, sizeof(thread_name), "P%d", r.pid);

    /* R-C13: sem_wait(empty) -> lock -> write -> unlock -> sem_post(full) */
    EventBus *bus = NULL;
    if (pthread_mutex_lock(&q->mutex) == 0) {
        bus = q->events;
        if (q->shutdown) {
            (void)pthread_mutex_unlock(&q->mutex);
            return;
        }
        (void)pthread_mutex_unlock(&q->mutex);
    }

    if (sem_trywait(&q->empty) == -1 && errno == EAGAIN) {
        emit_sem_blocked(bus, thread_name, "empty", r.pid);
        sem_wait_retry(&q->empty);
    }

    int d = 0;
    int emp = 0;
    int ful = 0;
    bool aborted = false;

    if (pthread_mutex_lock(&q->mutex) == 0) {
        bus = q->events;
        if (q->shutdown) {
            aborted = true;
        } else {
            q->buf[q->in] = r;
            q->in = (q->in + 1) % q->capacity;
            q->depth++;
            d = q->depth;
            emp = q->capacity - d;
            ful = d;
            if (emp < 0) {
                emp = 0;
            }
        }
        (void)pthread_mutex_unlock(&q->mutex);
    }

    if (aborted) {
        (void)sem_post(&q->empty);
        return;
    }

    (void)sem_post(&q->full);
    emit_queue_op(bus, EV_QUEUE_PUT, r.pid, d, emp, ful);
    emit_sem_post(bus, thread_name, "full", ful, r.pid);
}

Request queue_get(RequestQueue *q) {
    Request r;
    memset(&r, 0, sizeof(r));
    r.type = REQ_STOP;
    if (q == NULL) {
        return r;
    }

    EventBus *bus = NULL;
    if (pthread_mutex_lock(&q->mutex) == 0) {
        bus = q->events;
        (void)pthread_mutex_unlock(&q->mutex);
    }

    /* R-C13: sem_wait(full) -> lock -> read -> unlock -> sem_post(empty) */
    if (sem_trywait(&q->full) == -1 && errno == EAGAIN) {
        emit_sem_blocked(bus, "Allocator", "full", 0);
        sem_wait_retry(&q->full);
    }

    int d = 0;
    int emp = 0;
    int ful = 0;

    if (pthread_mutex_lock(&q->mutex) == 0) {
        bus = q->events;
        r = q->buf[q->out];
        q->out = (q->out + 1) % q->capacity;
        if (q->depth > 0) {
            q->depth--;
        }
        d = q->depth;
        emp = q->capacity - d;
        ful = d;
        if (emp < 0) {
            emp = 0;
        }
        (void)pthread_mutex_unlock(&q->mutex);
    }

    (void)sem_post(&q->empty);
    if (r.type != REQ_STOP) {
        emit_queue_op(bus, EV_QUEUE_GET, r.pid, d, emp, ful);
        emit_sem_post(bus, "Allocator", "empty", emp, r.pid);
    }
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

    if (pthread_mutex_lock(&q->mutex) == 0) {
        int cap = (q->capacity > 0) ? q->capacity : QUEUE_CAP;
        int d = q->depth;
        if (d < 0) {
            d = 0;
        }
        if (d > cap) {
            d = cap;
        }
        out->capacity = cap;
        out->depth    = d;
        out->full     = d;
        out->empty    = cap - d;
        (void)pthread_mutex_unlock(&q->mutex);
    }
}
