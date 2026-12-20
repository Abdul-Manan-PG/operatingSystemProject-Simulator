#include "memsim.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static int64_t now_ms(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0) {
        return 0;
    }
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000L);
}

static void sleep_ms(int ms) {
    if (ms <= 0) {
        return;
    }
    struct timespec req;
    req.tv_sec  = ms / 1000;
    req.tv_nsec = (long)(ms % 1000) * 1000000L;
    while (nanosleep(&req, &req) == -1 && errno == EINTR) {
        /* Continue remaining sleep on signal interruption. */
    }
}

int event_bus_init(EventBus *bus) {
    if (bus == NULL) {
        return -1;
    }

    memset(bus, 0, sizeof(*bus));
    bus->next_seq = 1;
    bus->mode     = MODE_PLAY;
    bus->speed_ms = 500;

    if (pthread_mutex_init(&bus->mutex, NULL) != 0) {
        return -1;
    }
    if (sem_init(&bus->step_sem, 0, 0) != 0) {
        (void)pthread_mutex_destroy(&bus->mutex);
        return -1;
    }
    return 0;
}

void event_bus_shutdown(EventBus *bus) {
    if (bus == NULL) {
        return;
    }
    if (pthread_mutex_lock(&bus->mutex) == 0) {
        bus->shutting_down = 1;
        (void)pthread_mutex_unlock(&bus->mutex);
    }
    /* Wake any thread blocked in pace() under MODE_STEP. */
    for (int i = 0; i < 4; i++) {
        (void)sem_post(&bus->step_sem);
    }
}

void event_bus_destroy(EventBus *bus) {
    if (bus == NULL) {
        return;
    }
    event_bus_shutdown(bus);
    (void)sem_destroy(&bus->step_sem);
    (void)pthread_mutex_destroy(&bus->mutex);
}

/* Removes the oldest EVENT_DECORATIVE entry from the ring buffer.
 * Caller must hold bus->mutex. Returns true if an entry was dropped. */
static bool drop_oldest_decorative_locked(EventBus *bus) {
    for (int i = 0; i < bus->count; i++) {
        int idx = (bus->tail + i) % EVENT_BUF_CAP;
        if (bus->buf[idx].kind == EVENT_DECORATIVE) {
            /* Compact subsequent entries backward to preserve FIFO order. */
            for (int j = i; j < bus->count - 1; j++) {
                int dst = (bus->tail + j) % EVENT_BUF_CAP;
                int src = (bus->tail + j + 1) % EVENT_BUF_CAP;
                bus->buf[dst] = bus->buf[src];
            }
            bus->head = (bus->head - 1 + EVENT_BUF_CAP) % EVENT_BUF_CAP;
            bus->count--;
            return true;
        }
    }
    return false;
}

void emit_event(EventBus *bus, EventType type, int pid, const char *json_data) {
    if (bus == NULL) {
        return;
    }

    EventKind kind = event_type_kind(type);

    if (pthread_mutex_lock(&bus->mutex) != 0) {
        return;
    }

    /* R-C18 / R-E4: never drop state events; drop oldest decorative if full. */
    if (bus->count >= EVENT_BUF_CAP) {
        if (!drop_oldest_decorative_locked(bus)) {
            if (kind == EVENT_DECORATIVE) {
                (void)pthread_mutex_unlock(&bus->mutex);
                return;
            }
            /* Buffer completely saturated with state events: overwrite oldest
             * only as a last resort to remain non-blocking. */
            bus->tail = (bus->tail + 1) % EVENT_BUF_CAP;
            bus->count--;
        }
    }

    SimEvent *ev = &bus->buf[bus->head];
    ev->seq  = bus->next_seq++;
    ev->t_ms = now_ms();
    ev->type = type;
    ev->kind = kind;
    ev->pid  = pid;
    if (json_data != NULL && json_data[0] != '\0') {
        (void)snprintf(ev->data, sizeof(ev->data), "%s", json_data);
    } else {
        (void)snprintf(ev->data, sizeof(ev->data), "{}");
    }

    bus->head = (bus->head + 1) % EVENT_BUF_CAP;
    bus->count++;

    (void)pthread_mutex_unlock(&bus->mutex);
}

int event_bus_drain(EventBus *bus, SimEvent *out, int max_out) {
    if (bus == NULL || out == NULL || max_out <= 0) {
        return 0;
    }

    int drained = 0;
    if (pthread_mutex_lock(&bus->mutex) == 0) {
        while (bus->count > 0 && drained < max_out) {
            out[drained] = bus->buf[bus->tail];
            bus->tail = (bus->tail + 1) % EVENT_BUF_CAP;
            bus->count--;
            drained++;
        }
        (void)pthread_mutex_unlock(&bus->mutex);
    }
    return drained;
}

void event_bus_set_mode(EventBus *bus, PlaybackMode mode) {
    if (bus == NULL) {
        return;
    }
    PlaybackMode prev = MODE_PLAY;
    if (pthread_mutex_lock(&bus->mutex) == 0) {
        prev = bus->mode;
        bus->mode = mode;
        (void)pthread_mutex_unlock(&bus->mutex);
    }
    /* Release any waiter if leaving MODE_STEP. */
    if (prev == MODE_STEP && mode != MODE_STEP) {
        (void)sem_post(&bus->step_sem);
    }
}

void event_bus_set_speed(EventBus *bus, int speed_ms) {
    if (bus == NULL) {
        return;
    }
    if (speed_ms < 0) {
        speed_ms = 0;
    }
    if (speed_ms > 5000) {
        speed_ms = 5000;
    }
    if (pthread_mutex_lock(&bus->mutex) == 0) {
        bus->speed_ms = speed_ms;
        (void)pthread_mutex_unlock(&bus->mutex);
    }
}

void event_bus_step(EventBus *bus) {
    if (bus == NULL) {
        return;
    }
    (void)sem_post(&bus->step_sem);
}

uint64_t event_bus_current_seq(EventBus *bus) {
    if (bus == NULL) {
        return 0;
    }
    uint64_t seq = 0;
    if (pthread_mutex_lock(&bus->mutex) == 0) {
        seq = (bus->next_seq > 0) ? (bus->next_seq - 1) : 0;
        (void)pthread_mutex_unlock(&bus->mutex);
    }
    return seq;
}

PlaybackMode event_bus_get_mode(EventBus *bus) {
    if (bus == NULL) {
        return MODE_PLAY;
    }
    PlaybackMode mode = MODE_PLAY;
    if (pthread_mutex_lock(&bus->mutex) == 0) {
        mode = bus->mode;
        (void)pthread_mutex_unlock(&bus->mutex);
    }
    return mode;
}

void pace(EventBus *bus) {
    if (bus == NULL) {
        return;
    }

    PlaybackMode mode = MODE_FAST;
    int speed_ms = 0;
    int shutting_down = 0;

    if (pthread_mutex_lock(&bus->mutex) == 0) {
        mode = bus->mode;
        speed_ms = bus->speed_ms;
        shutting_down = bus->shutting_down;
        (void)pthread_mutex_unlock(&bus->mutex);
    }

    if (shutting_down || mode == MODE_FAST) {
        return;
    }
    if (mode == MODE_PLAY) {
        sleep_ms(speed_ms);
        return;
    }
    if (mode == MODE_STEP) {
        while (sem_wait(&bus->step_sem) == -1 && errno == EINTR) {
            if (pthread_mutex_lock(&bus->mutex) == 0) {
                shutting_down = bus->shutting_down;
                (void)pthread_mutex_unlock(&bus->mutex);
            }
            if (shutting_down) {
                return;
            }
        }
    }
}

const char *event_type_name(EventType type) {
    switch (type) {
        case EV_REQUEST_CREATED:  return "REQUEST_CREATED";
        case EV_QUEUE_PUT:        return "QUEUE_PUT";
        case EV_QUEUE_GET:        return "QUEUE_GET";
        case EV_SEM_WAIT_BLOCKED: return "SEM_WAIT_BLOCKED";
        case EV_SEM_POST:         return "SEM_POST";
        case EV_MUTEX_LOCK:       return "MUTEX_LOCK";
        case EV_MUTEX_WAIT:       return "MUTEX_WAIT";
        case EV_MUTEX_UNLOCK:     return "MUTEX_UNLOCK";
        case EV_FIT_SCAN:         return "FIT_SCAN";
        case EV_FIT_CHOSEN:       return "FIT_CHOSEN";
        case EV_BLOCK_SPLIT:      return "BLOCK_SPLIT";
        case EV_ALLOC_FAILED:     return "ALLOC_FAILED";
        case EV_BLOCK_FREED:      return "BLOCK_FREED";
        case EV_BLOCK_MERGED:     return "BLOCK_MERGED";
        case EV_COMPACT_START:    return "COMPACT_START";
        case EV_BLOCK_MOVED:      return "BLOCK_MOVED";
        case EV_COMPACT_END:      return "COMPACT_END";
        case EV_RACE_DETECTED:    return "RACE_DETECTED";
        case EV_STATS_UPDATED:    return "STATS_UPDATED";
        default:                  return "UNKNOWN";
    }
}

EventKind event_type_kind(EventType type) {
    return (type == EV_FIT_SCAN) ? EVENT_DECORATIVE : EVENT_STATE;
}

const char *mode_to_string(PlaybackMode mode) {
    switch (mode) {
        case MODE_PLAY: return "play";
        case MODE_STEP: return "step";
        case MODE_FAST: return "fast";
        default:        return "play";
    }
}

bool mode_from_string(const char *str, PlaybackMode *out) {
    if (str == NULL || out == NULL) {
        return false;
    }
    if (strcmp(str, "play") == 0) {
        *out = MODE_PLAY;
        return true;
    }
    if (strcmp(str, "step") == 0) {
        *out = MODE_STEP;
        return true;
    }
    if (strcmp(str, "fast") == 0) {
        *out = MODE_FAST;
        return true;
    }
    return false;
}
