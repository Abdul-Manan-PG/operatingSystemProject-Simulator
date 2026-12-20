#include "memsim.h"

#include "cJSON.h"
#include "mongoose.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define JSON_HEADERS "Content-Type: application/json\r\n"

static void send_json_obj(struct mg_connection *c, int status, cJSON *obj) {
    char *text = cJSON_PrintUnformatted(obj);
    if (text == NULL) {
        mg_http_reply(c, 500, JSON_HEADERS,
                      "{\"error\":\"JSON serialization failed\",\"code\":\"INTERNAL\"}");
        return;
    }
    mg_http_reply(c, status, JSON_HEADERS, "%s", text);
    cJSON_free(text);
}

static void send_error(struct mg_connection *c,
                       int status,
                       const char *code,
                       const char *msg) {
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        mg_http_reply(c, status, JSON_HEADERS,
                      "{\"error\":\"Request failed\",\"code\":\"ERROR\"}");
        return;
    }
    cJSON_AddStringToObject(obj, "error", msg);
    cJSON_AddStringToObject(obj, "code", code);
    send_json_obj(c, status, obj);
    cJSON_Delete(obj);
}

static cJSON *parse_body_json(struct mg_connection *c,
                              const struct mg_http_message *hm) {
    if (hm->body.len == 0) {
        send_error(c, 400, "BAD_REQUEST", "Request body is required");
        return NULL;
    }
    if (hm->body.len > MAX_API_BODY) {
        send_error(c, 400, "BAD_REQUEST", "Request body too large");
        return NULL;
    }

    char *buf = (char *)malloc(hm->body.len + 1);
    if (buf == NULL) {
        send_error(c, 500, "INTERNAL", "Out of memory");
        return NULL;
    }
    memcpy(buf, hm->body.buf, hm->body.len);
    buf[hm->body.len] = '\0';

    cJSON *root = cJSON_Parse(buf);
    free(buf);
    if (root == NULL || !cJSON_IsObject(root)) {
        if (root != NULL) {
            cJSON_Delete(root);
        }
        send_error(c, 400, "BAD_REQUEST", "Invalid JSON object");
        return NULL;
    }
    return root;
}

static const char *proc_state_to_string(ProcessState state) {
    switch (state) {
        case PROC_WAITING:    return "waiting";
        case PROC_RUNNING:    return "running";
        case PROC_TERMINATED: return "terminated";
        default:              return "waiting";
    }
}

static cJSON *build_snapshot_json(const Snapshot *snap) {
    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        return NULL;
    }

    cJSON_AddNumberToObject(root, "total", snap->total);
    cJSON_AddStringToObject(root, "policy", policy_to_string(snap->policy));

    cJSON *blocks = cJSON_AddArrayToObject(root, "blocks");
    for (int i = 0; i < snap->block_count; i++) {
        const SnapshotBlock *b = &snap->blocks[i];
        cJSON *item = cJSON_CreateObject();
        cJSON_AddNumberToObject(item, "id", b->id);
        cJSON_AddNumberToObject(item, "start", b->start);
        cJSON_AddNumberToObject(item, "size", b->size);
        cJSON_AddStringToObject(item, "state",
                                b->state == BLOCK_USED ? "USED" : "FREE");
        cJSON_AddNumberToObject(item, "pid", b->pid);
        cJSON_AddItemToArray(blocks, item);
    }

    cJSON *stats = cJSON_AddObjectToObject(root, "stats");
    cJSON_AddNumberToObject(stats, "used", snap->stats.used);
    cJSON_AddNumberToObject(stats, "free", snap->stats.free);
    cJSON_AddNumberToObject(stats, "freeBlocks", snap->stats.free_blocks);
    cJSON_AddNumberToObject(stats, "largestFree", snap->stats.largest_free);
    cJSON_AddNumberToObject(stats, "extFrag", snap->stats.ext_frag);
    cJSON_AddNumberToObject(stats, "allocOk", snap->stats.alloc_ok);
    cJSON_AddNumberToObject(stats, "allocFail", snap->stats.alloc_fail);
    cJSON_AddNumberToObject(stats, "compactions", snap->stats.compactions);

    cJSON *queue = cJSON_AddObjectToObject(root, "queue");
    cJSON_AddNumberToObject(queue, "depth", snap->queue.depth);
    cJSON_AddNumberToObject(queue, "capacity", snap->queue.capacity);
    cJSON_AddNumberToObject(queue, "empty", snap->queue.empty);
    cJSON_AddNumberToObject(queue, "full", snap->queue.full);

    cJSON *procs = cJSON_AddArrayToObject(root, "processes");
    for (int i = 0; i < snap->process_count; i++) {
        const SnapshotProcess *pr = &snap->processes[i];
        cJSON *item = cJSON_CreateObject();
        cJSON_AddNumberToObject(item, "pid", pr->pid);
        cJSON_AddNumberToObject(item, "size", pr->size);
        cJSON_AddStringToObject(item, "state", proc_state_to_string(pr->state));
        cJSON_AddNumberToObject(item, "start", pr->start);
        cJSON_AddItemToArray(procs, item);
    }

    cJSON_AddStringToObject(root, "mode", mode_to_string(snap->mode));
    cJSON_AddBoolToObject(root, "unsafe", snap->unsafe != 0);
    cJSON_AddBoolToObject(root, "autoCompact", snap->auto_compact != 0);
    cJSON_AddNumberToObject(root, "seq", (double)snap->seq);

    return root;
}

static void handle_get_snapshot(struct mg_connection *c, SimContext *ctx) {
    Snapshot snap;
    pool_snapshot(ctx, &snap);

    cJSON *json = build_snapshot_json(&snap);
    if (json == NULL) {
        send_error(c, 500, "INTERNAL", "Failed to build snapshot JSON");
        return;
    }
    send_json_obj(c, 200, json);
    cJSON_Delete(json);
}

static void emit_snapshot_stats_event(SimContext *ctx) {
    Snapshot snap;
    pool_snapshot(ctx, &snap);

    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return;
    }
    cJSON_AddNumberToObject(obj, "used", snap.stats.used);
    cJSON_AddNumberToObject(obj, "free", snap.stats.free);
    cJSON_AddNumberToObject(obj, "freeBlocks", snap.stats.free_blocks);
    cJSON_AddNumberToObject(obj, "largestFree", snap.stats.largest_free);
    cJSON_AddNumberToObject(obj, "extFrag", snap.stats.ext_frag);
    cJSON_AddNumberToObject(obj, "allocOk", snap.stats.alloc_ok);
    cJSON_AddNumberToObject(obj, "allocFail", snap.stats.alloc_fail);
    cJSON_AddNumberToObject(obj, "compactions", snap.stats.compactions);

    char *text = cJSON_PrintUnformatted(obj);
    cJSON_Delete(obj);
    if (text != NULL) {
        emit_event(&ctx->events, EV_STATS_UPDATED, 0, text);
        cJSON_free(text);
    }
}

static bool is_valid_int_json(const cJSON *item) {
    return item != NULL &&
           cJSON_IsNumber(item) &&
           item->valuedouble == (double)item->valueint;
}

static void handle_post_init(struct mg_connection *c,
                             const struct mg_http_message *hm,
                             SimContext *ctx) {
    cJSON *body = parse_body_json(c, hm);
    if (body == NULL) {
        return;
    }

    const cJSON *size_item = cJSON_GetObjectItemCaseSensitive(body, "size");
    const cJSON *pol_item  = cJSON_GetObjectItemCaseSensitive(body, "policy");

    int size = 1000;
    if (size_item != NULL) {
        if (!is_valid_int_json(size_item) || size_item->valueint <= 0 ||
            size_item->valueint > 1000000) {
            cJSON_Delete(body);
            send_error(c, 400, "BAD_REQUEST",
                       "Field 'size' must be an integer between 1 and 1000000");
            return;
        }
        size = size_item->valueint;
    }

    Policy pol = FIRST_FIT;
    if (pol_item != NULL) {
        if (!cJSON_IsString(pol_item) ||
            !policy_from_string(pol_item->valuestring, &pol)) {
            cJSON_Delete(body);
            send_error(c, 400, "BAD_REQUEST",
                       "Field 'policy' must be FIRST_FIT, BEST_FIT, or WORST_FIT");
            return;
        }
    }
    cJSON_Delete(body);

    /* Phase 5: safely wait for idle workers and reset pool under pool->lock. */
    threads_wait_idle(ctx);
    if (pool_reset(&ctx->pool, size, pol) != 0) {
        send_error(c, 500, "INTERNAL", "Failed to reinitialize memory pool");
        return;
    }
    proc_table_sync_from_pool(&ctx->processes, &ctx->pool);

    emit_snapshot_stats_event(ctx);
    handle_get_snapshot(c, ctx);
}

static void handle_get_processes(struct mg_connection *c, SimContext *ctx) {
    SnapshotProcess list[MAX_PROCESSES];
    int count = proc_snapshot_copy(&ctx->processes, list, MAX_PROCESSES);

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        send_error(c, 500, "INTERNAL", "Failed to build processes JSON");
        return;
    }
    cJSON *arr = cJSON_AddArrayToObject(root, "processes");
    for (int i = 0; i < count; i++) {
        cJSON *item = cJSON_CreateObject();
        cJSON_AddNumberToObject(item, "pid", list[i].pid);
        cJSON_AddNumberToObject(item, "size", list[i].size);
        cJSON_AddStringToObject(item, "state", proc_state_to_string(list[i].state));
        cJSON_AddNumberToObject(item, "start", list[i].start);
        cJSON_AddItemToArray(arr, item);
    }

    send_json_obj(c, 200, root);
    cJSON_Delete(root);
}

static void handle_post_process(struct mg_connection *c,
                                const struct mg_http_message *hm,
                                SimContext *ctx) {
    cJSON *body = parse_body_json(c, hm);
    if (body == NULL) {
        return;
    }

    const cJSON *pid_item  = cJSON_GetObjectItemCaseSensitive(body, "pid");
    const cJSON *size_item = cJSON_GetObjectItemCaseSensitive(body, "size");
    const cJSON *hold_item = cJSON_GetObjectItemCaseSensitive(body, "holdMs");

    if (!is_valid_int_json(pid_item) || pid_item->valueint <= 0) {
        cJSON_Delete(body);
        send_error(c, 400, "BAD_REQUEST",
                   "Field 'pid' must be a positive integer");
        return;
    }
    if (!is_valid_int_json(size_item) || size_item->valueint <= 0) {
        cJSON_Delete(body);
        send_error(c, 400, "BAD_REQUEST",
                   "Field 'size' must be a positive integer");
        return;
    }

    int hold_ms = 0;
    if (hold_item != NULL) {
        if (!is_valid_int_json(hold_item) || hold_item->valueint < 0 ||
            hold_item->valueint > 60000) {
            cJSON_Delete(body);
            send_error(c, 400, "BAD_REQUEST",
                       "Field 'holdMs' must be an integer between 0 and 60000");
            return;
        }
        hold_ms = hold_item->valueint;
    }

    int pid  = pid_item->valueint;
    int size = size_item->valueint;
    cJSON_Delete(body);

    int pool_total = 0;
    if (pthread_mutex_lock(&ctx->pool.lock) == 0) {
        pool_total = ctx->pool.total_size;
        (void)pthread_mutex_unlock(&ctx->pool.lock);
    }

    if (size > pool_total) {
        cJSON *err = cJSON_CreateObject();
        cJSON_AddStringToObject(err, "error", "Requested size exceeds total memory");
        cJSON_AddStringToObject(err, "code", "BAD_REQUEST");
        cJSON_AddStringToObject(err, "reason", "INSUFFICIENT");
        send_json_obj(c, 400, err);
        cJSON_Delete(err);
        return;
    }

    int add_rc = proc_add(&ctx->processes, pid, size);
    if (add_rc == -2) {
        send_error(c, 409, "CONFLICT", "PID already exists");
        return;
    }
    if (add_rc < 0) {
        send_error(c, 400, "BAD_REQUEST", "Process table full or invalid PID");
        return;
    }

    /* R-A1 / R-C14: spawn producer thread that enqueues into bounded queue. */
    if (threads_spawn_process(ctx, pid, size, hold_ms) != 0) {
        (void)proc_remove(&ctx->processes, pid);
        send_error(c, 500, "INTERNAL", "Failed to spawn process thread");
        return;
    }

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddBoolToObject(resp, "queued", 1);
    cJSON_AddNumberToObject(resp, "pid", pid);
    cJSON_AddNumberToObject(resp, "size", size);
    cJSON_AddNumberToObject(resp, "holdMs", hold_ms);
    send_json_obj(c, 200, resp);
    cJSON_Delete(resp);
}

static void handle_delete_process(struct mg_connection *c,
                                  const struct mg_http_message *hm,
                                  SimContext *ctx) {
    struct mg_str caps[1];
    memset(caps, 0, sizeof(caps));
    if (!mg_match(hm->uri, mg_str("/api/process/*"), caps) ||
        caps[0].len == 0 || caps[0].len >= 32) {
        send_error(c, 400, "BAD_REQUEST", "Valid numeric PID is required");
        return;
    }

    char buf[32];
    memcpy(buf, caps[0].buf, caps[0].len);
    buf[caps[0].len] = '\0';

    char *end = NULL;
    errno = 0;
    long pid_val = strtol(buf, &end, 10);
    if (errno != 0 || end == buf || *end != '\0' ||
        pid_val <= 0 || pid_val > 2147483647L) {
        send_error(c, 400, "BAD_REQUEST", "PID must be a positive integer");
        return;
    }

    int pid = (int)pid_val;
    int freed = pool_free_ex(&ctx->pool, pid);
    int term_rc = proc_terminate(&ctx->processes, pid);
    if (freed < 0) {
        send_error(c, 400, "BAD_REQUEST", "Invalid PID");
        return;
    }
    if (freed == 0 && term_rc != 0) {
        send_error(c, 404, "NOT_FOUND", "No such process");
        return;
    }

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddBoolToObject(resp, "freed", 1);
    cJSON_AddNumberToObject(resp, "pid", pid);
    cJSON_AddNumberToObject(resp, "blocksFreed", freed);
    send_json_obj(c, 200, resp);
    cJSON_Delete(resp);
}

static void handle_post_compact(struct mg_connection *c,
                                const struct mg_http_message *hm,
                                SimContext *ctx) {
    if (hm->body.len > 0) {
        cJSON *body = parse_body_json(c, hm);
        if (body == NULL) {
            return;
        }
        const cJSON *auto_item = cJSON_GetObjectItemCaseSensitive(body, "autoCompact");
        if (auto_item != NULL) {
            if (!cJSON_IsBool(auto_item)) {
                cJSON_Delete(body);
                send_error(c, 400, "BAD_REQUEST",
                           "Field 'autoCompact' must be a boolean");
                return;
            }
            int enabled = cJSON_IsTrue(auto_item) ? 1 : 0;
            cJSON_Delete(body);
            pool_set_auto_compact(&ctx->pool, enabled);

            cJSON *resp = cJSON_CreateObject();
            cJSON_AddBoolToObject(resp, "autoCompact", enabled != 0);
            send_json_obj(c, 200, resp);
            cJSON_Delete(resp);
            return;
        }
        cJSON_Delete(body);
    }

    int moved = pool_compact_ex(&ctx->pool);
    if (moved < 0) {
        send_error(c, 500, "INTERNAL", "Compaction failed");
        return;
    }
    proc_table_refresh_addresses(&ctx->processes, &ctx->pool);

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddBoolToObject(resp, "compacted", 1);
    cJSON_AddNumberToObject(resp, "blocksMoved", moved);
    send_json_obj(c, 200, resp);
    cJSON_Delete(resp);
}

static void handle_post_scenario(struct mg_connection *c,
                                 const struct mg_http_message *hm,
                                 SimContext *ctx) {
    struct mg_str caps[1];
    memset(caps, 0, sizeof(caps));
    if (!mg_match(hm->uri, mg_str("/api/scenario/*"), caps) ||
        caps[0].len == 0 || caps[0].len >= 16) {
        send_error(c, 404, "NOT_FOUND", "Unknown scenario ID");
        return;
    }

    char id[16];
    memcpy(id, caps[0].buf, caps[0].len);
    id[caps[0].len] = '\0';

    if (strcmp(id, "L1") == 0 || strcmp(id, "L2") == 0 ||
        strcmp(id, "L3") == 0 || strcmp(id, "L3-none") == 0 ||
        strcmp(id, "L3-left") == 0 || strcmp(id, "L3-right") == 0 ||
        strcmp(id, "L3-both") == 0 || strcmp(id, "L4") == 0 ||
        strcmp(id, "L5") == 0 || strcmp(id, "L5-s06") == 0 ||
        strcmp(id, "L6") == 0 || strcmp(id, "L7") == 0) {
        threads_wait_idle(ctx);
        int qcap = (strcmp(id, "L6") == 0) ? 3 : QUEUE_CAP;
        (void)queue_reset_cap(&ctx->queue, qcap);
        if (pool_load_scenario(&ctx->pool, id) != 0) {
            send_error(c, 500, "INTERNAL", "Failed to load scenario preset");
            return;
        }
        proc_table_sync_from_pool(&ctx->processes, &ctx->pool);
        emit_snapshot_stats_event(ctx);
        handle_get_snapshot(c, ctx);
        return;
    }

    if (strcmp(id, "L8") == 0) {
        send_error(c, 501, "NOT_IMPLEMENTED",
                   "Scenario preset is scheduled for a later phase");
        return;
    }

    send_error(c, 404, "NOT_FOUND", "Unknown scenario ID");
}

static void handle_post_policy(struct mg_connection *c,
                               const struct mg_http_message *hm,
                               SimContext *ctx) {
    cJSON *body = parse_body_json(c, hm);
    if (body == NULL) {
        return;
    }

    const cJSON *pol_item = cJSON_GetObjectItemCaseSensitive(body, "policy");
    Policy pol = FIRST_FIT;
    if (!cJSON_IsString(pol_item) ||
        !policy_from_string(pol_item->valuestring, &pol)) {
        cJSON_Delete(body);
        send_error(c, 400, "BAD_REQUEST",
                   "Field 'policy' must be FIRST_FIT, BEST_FIT, or WORST_FIT");
        return;
    }
    cJSON_Delete(body);

    pool_set_policy(&ctx->pool, pol);

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddStringToObject(resp, "policy", policy_to_string(pol));
    send_json_obj(c, 200, resp);
    cJSON_Delete(resp);
}

static void handle_post_mode(struct mg_connection *c,
                             const struct mg_http_message *hm,
                             SimContext *ctx) {
    cJSON *body = parse_body_json(c, hm);
    if (body == NULL) {
        return;
    }

    const cJSON *mode_item = cJSON_GetObjectItemCaseSensitive(body, "mode");
    PlaybackMode mode = MODE_PLAY;
    if (!cJSON_IsString(mode_item) ||
        !mode_from_string(mode_item->valuestring, &mode)) {
        cJSON_Delete(body);
        send_error(c, 400, "BAD_REQUEST",
                   "Field 'mode' must be play, step, or fast");
        return;
    }
    cJSON_Delete(body);

    event_bus_set_mode(&ctx->events, mode);

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddStringToObject(resp, "mode", mode_to_string(mode));
    send_json_obj(c, 200, resp);
    cJSON_Delete(resp);
}

static void handle_post_speed(struct mg_connection *c,
                              const struct mg_http_message *hm,
                              SimContext *ctx) {
    cJSON *body = parse_body_json(c, hm);
    if (body == NULL) {
        return;
    }

    const cJSON *ms_item = cJSON_GetObjectItemCaseSensitive(body, "ms");
    if (!cJSON_IsNumber(ms_item) || ms_item->valueint < 0 ||
        ms_item->valueint > 5000) {
        cJSON_Delete(body);
        send_error(c, 400, "BAD_REQUEST",
                   "Field 'ms' must be an integer between 0 and 5000");
        return;
    }
    int ms = ms_item->valueint;
    cJSON_Delete(body);

    event_bus_set_speed(&ctx->events, ms);

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddNumberToObject(resp, "ms", ms);
    send_json_obj(c, 200, resp);
    cJSON_Delete(resp);
}

static void handle_post_step(struct mg_connection *c, SimContext *ctx) {
    event_bus_step(&ctx->events);
    cJSON *resp = cJSON_CreateObject();
    cJSON_AddBoolToObject(resp, "stepped", 1);
    send_json_obj(c, 200, resp);
    cJSON_Delete(resp);
}

static void handle_post_unsafe(struct mg_connection *c,
                               const struct mg_http_message *hm,
                               SimContext *ctx) {
    cJSON *body = parse_body_json(c, hm);
    if (body == NULL) {
        return;
    }

    const cJSON *enabled_item = cJSON_GetObjectItemCaseSensitive(body, "enabled");
    if (!cJSON_IsBool(enabled_item)) {
        cJSON_Delete(body);
        send_error(c, 400, "BAD_REQUEST",
                   "Field 'enabled' must be a boolean");
        return;
    }
    int enabled = cJSON_IsTrue(enabled_item) ? 1 : 0;

    const cJSON *run_item = cJSON_GetObjectItemCaseSensitive(body, "runDemo");
    bool run_demo = (run_item != NULL && cJSON_IsBool(run_item) && cJSON_IsTrue(run_item));

    int threads = 2;
    const cJSON *threads_item = cJSON_GetObjectItemCaseSensitive(body, "threads");
    if (threads_item != NULL && is_valid_int_json(threads_item)) {
        threads = threads_item->valueint;
    }

    int req_size = 200;
    const cJSON *size_item = cJSON_GetObjectItemCaseSensitive(body, "size");
    if (size_item != NULL && is_valid_int_json(size_item) && size_item->valueint > 0) {
        req_size = size_item->valueint;
    }
    cJSON_Delete(body);

    if (!run_demo) {
        pool_set_unsafe(&ctx->pool, enabled);
        cJSON *resp = cJSON_CreateObject();
        cJSON_AddBoolToObject(resp, "unsafe", enabled != 0);
        send_json_obj(c, 200, resp);
        cJSON_Delete(resp);
        return;
    }

    threads_wait_idle(ctx);
    (void)pool_load_scenario(&ctx->pool, "L7");
    pool_set_unsafe(&ctx->pool, enabled);

    int violations = pool_run_race_demo(&ctx->pool, threads, req_size, enabled);
    if (violations == 0) {
        proc_table_sync_from_pool(&ctx->processes, &ctx->pool);
    }

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddBoolToObject(resp, "unsafe", enabled != 0);
    cJSON_AddBoolToObject(resp, "ranDemo", 1);
    cJSON_AddNumberToObject(resp, "racesDetected", violations > 0 ? violations : 0);
    cJSON_AddBoolToObject(resp, "consistent", violations == 0 ? 1 : 0);
    send_json_obj(c, 200, resp);
    cJSON_Delete(resp);
}

static bool is_method(const struct mg_http_message *hm, const char *method) {
    return mg_strcmp(hm->method, mg_str(method)) == 0;
}

static void http_handler(struct mg_connection *c,
                         int ev,
                         void *ev_data) {
    if (ev != MG_EV_HTTP_MSG) {
        return;
    }

    SimContext *ctx = (SimContext *)c->fn_data;
    struct mg_http_message *hm = (struct mg_http_message *)ev_data;

    if (mg_match(hm->uri, mg_str("/ws"), NULL)) {
        mg_ws_upgrade(c, hm, NULL);
        return;
    }

    if (is_method(hm, "GET") && mg_match(hm->uri, mg_str("/api/snapshot"), NULL)) {
        handle_get_snapshot(c, ctx);
        return;
    }
    if (is_method(hm, "POST") && mg_match(hm->uri, mg_str("/api/init"), NULL)) {
        handle_post_init(c, hm, ctx);
        return;
    }
    if (is_method(hm, "POST") && mg_match(hm->uri, mg_str("/api/policy"), NULL)) {
        handle_post_policy(c, hm, ctx);
        return;
    }
    if (is_method(hm, "POST") && mg_match(hm->uri, mg_str("/api/mode"), NULL)) {
        handle_post_mode(c, hm, ctx);
        return;
    }
    if (is_method(hm, "POST") && mg_match(hm->uri, mg_str("/api/speed"), NULL)) {
        handle_post_speed(c, hm, ctx);
        return;
    }
    if (is_method(hm, "POST") && mg_match(hm->uri, mg_str("/api/step"), NULL)) {
        handle_post_step(c, ctx);
        return;
    }
    if (is_method(hm, "POST") && mg_match(hm->uri, mg_str("/api/unsafe"), NULL)) {
        handle_post_unsafe(c, hm, ctx);
        return;
    }

    if (is_method(hm, "GET") && mg_match(hm->uri, mg_str("/api/processes"), NULL)) {
        handle_get_processes(c, ctx);
        return;
    }
    if (is_method(hm, "POST") && mg_match(hm->uri, mg_str("/api/process"), NULL)) {
        handle_post_process(c, hm, ctx);
        return;
    }
    if (is_method(hm, "DELETE") && mg_match(hm->uri, mg_str("/api/process/*"), NULL)) {
        handle_delete_process(c, hm, ctx);
        return;
    }
    if (is_method(hm, "POST") && mg_match(hm->uri, mg_str("/api/compact"), NULL)) {
        handle_post_compact(c, hm, ctx);
        return;
    }
    if (is_method(hm, "POST") && mg_match(hm->uri, mg_str("/api/scenario/*"), NULL)) {
        handle_post_scenario(c, hm, ctx);
        return;
    }

    /* Phase 7 endpoint declared in docs/context.md §6 */
    if (is_method(hm, "POST") && mg_match(hm->uri, mg_str("/api/compare"), NULL)) {
        send_error(c, 501, "NOT_IMPLEMENTED",
                   "Endpoint is scheduled for a later phase");
        return;
    }

    send_error(c, 404, "NOT_FOUND", "Unknown API route");
}

static void broadcast_pending_events(struct mg_mgr *mgr, EventBus *bus) {
    SimEvent batch[32];
    int n = event_bus_drain(bus, batch, 32);
    if (n <= 0) {
        return;
    }

    for (int i = 0; i < n; i++) {
        cJSON *frame = cJSON_CreateObject();
        if (frame == NULL) {
            continue;
        }
        cJSON_AddNumberToObject(frame, "seq", (double)batch[i].seq);
        cJSON_AddNumberToObject(frame, "t", (double)batch[i].t_ms);
        cJSON_AddStringToObject(frame, "type", event_type_name(batch[i].type));
        cJSON_AddStringToObject(frame, "kind",
                                batch[i].kind == EVENT_DECORATIVE
                                    ? "decorative"
                                    : "state");
        cJSON_AddNumberToObject(frame, "pid", batch[i].pid);

        cJSON *data = cJSON_Parse(batch[i].data);
        if (data == NULL || !cJSON_IsObject(data)) {
            if (data != NULL) {
                cJSON_Delete(data);
            }
            data = cJSON_CreateObject();
        }
        cJSON_AddItemToObject(frame, "data", data);

        char *text = cJSON_PrintUnformatted(frame);
        cJSON_Delete(frame);
        if (text == NULL) {
            continue;
        }

        size_t len = strlen(text);
        for (struct mg_connection *conn = mgr->conns;
             conn != NULL;
             conn = conn->next) {
            if (conn->is_websocket) {
                (void)mg_ws_send(conn, text, len, WEBSOCKET_OP_TEXT);
            }
        }
        cJSON_free(text);
    }
}

int api_run_server(SimContext *ctx, int port) {
    if (ctx == NULL || port <= 0 || port > 65535) {
        return -1;
    }

    char listen_url[64];
    (void)snprintf(listen_url, sizeof(listen_url), "http://0.0.0.0:%d", port);

    struct mg_mgr mgr;
    mg_mgr_init(&mgr);

    struct mg_connection *listener = mg_http_listen(&mgr, listen_url, http_handler, ctx);
    if (listener == NULL) {
        fprintf(stderr, "Error: failed to listen on %s\n", listen_url);
        mg_mgr_free(&mgr);
        return -1;
    }

    printf("memsim backend listening on %s (WebSocket: /ws, API: /api/snapshot)\n",
           listen_url);
    fflush(stdout);

    while (ctx->stop_flag == NULL || !(*ctx->stop_flag)) {
        mg_mgr_poll(&mgr, 50);
        broadcast_pending_events(&mgr, &ctx->events);
    }

    printf("\nShutting down memsim server...\n");
    mg_mgr_free(&mgr);
    return 0;
}

static void print_cli_snapshot(SimContext *ctx) {
    Snapshot snap;
    pool_snapshot(ctx, &snap);

    printf("\n=== Pool Snapshot (seq=%llu, policy=%s, total=%d KB) ===\n",
           (unsigned long long)snap.seq,
           policy_to_string(snap.policy),
           snap.total);
    printf("Blocks (%d):\n", snap.block_count);
    for (int i = 0; i < snap.block_count; i++) {
        const SnapshotBlock *b = &snap.blocks[i];
        printf("  [id=%d] %d-%d (%d KB) %s (pid=%d)\n",
               b->id, b->start, b->start + b->size - 1, b->size,
               b->state == BLOCK_USED ? "USED" : "FREE", b->pid);
    }
    printf("Stats: used=%d KB, free=%d KB, freeBlocks=%d, largestFree=%d KB, extFrag=%.1f%%\n",
           snap.stats.used, snap.stats.free, snap.stats.free_blocks,
           snap.stats.largest_free, snap.stats.ext_frag * 100.0);
    printf("Queue: depth=%d/%d (empty=%d, full=%d)\n",
           snap.queue.depth, snap.queue.capacity,
           snap.queue.empty, snap.queue.full);
}

static bool read_int_line(const char *prompt, int *out) {
    char buf[64];
    printf("%s", prompt);
    fflush(stdout);
    if (fgets(buf, sizeof(buf), stdin) == NULL) {
        return false;
    }
    char *end = NULL;
    errno = 0;
    long val = strtol(buf, &end, 10);
    if (errno != 0 || end == buf || (*end != '\n' && *end != '\0')) {
        return false;
    }
    if (val < -2147483647L || val > 2147483647L) {
        return false;
    }
    *out = (int)val;
    return true;
}

int api_run_cli(SimContext *ctx) {
    if (ctx == NULL) {
        return -1;
    }

    printf("Memory Allocation & Synchronization Simulator — CLI Fallback (Phase 3)\n");
    while (ctx->stop_flag == NULL || !(*ctx->stop_flag)) {
        printf("\nMenu:\n");
        printf("  1. Show snapshot\n");
        printf("  2. Allocate process\n");
        printf("  3. List processes\n");
        printf("  4. Free / terminate process\n");
        printf("  5. Compact memory\n");
        printf("  6. Toggle auto-compaction\n");
        printf("  7. Switch policy\n");
        printf("  8. Load scenario (L1 / L2 / L3 / L4 / L5 / L5-s06)\n");
        printf("  9. Reset pool\n");
        printf(" 10. Quit\n");

        int choice = 0;
        if (!read_int_line("Select option: ", &choice)) {
            if (feof(stdin)) {
                break;
            }
            printf("Invalid input. Please enter a number (1-10).\n");
            continue;
        }

        if (choice == 1) {
            print_cli_snapshot(ctx);
        } else if (choice == 2) {
            int pid = 0;
            int size = 0;
            if (!read_int_line("Enter PID (> 0): ", &pid) || pid <= 0) {
                printf("Invalid PID.\n");
                continue;
            }
            if (!read_int_line("Enter size in KB (> 0): ", &size) || size <= 0) {
                printf("Invalid size.\n");
                continue;
            }
            int add_rc = proc_add(&ctx->processes, pid, size);
            if (add_rc == -2) {
                printf("Rejected: PID %d already exists.\n", pid);
                continue;
            }
            if (add_rc < 0) {
                printf("Rejected: process table full.\n");
                continue;
            }
            AllocFailReason reason = ALLOC_OK;
            int start = pool_alloc(&ctx->pool, pid, size, &reason);
            if (start >= 0) {
                (void)proc_set_running(&ctx->processes, pid, start);
                proc_table_refresh_addresses(&ctx->processes, &ctx->pool);
                printf("Allocated P%d (%d KB) at address %d-%d.\n",
                       pid, size, start, start + size - 1);
            } else {
                (void)proc_remove(&ctx->processes, pid);
                printf("Allocation failed for P%d (%d KB): %s.\n",
                       pid, size, alloc_fail_reason_to_string(reason));
            }
        } else if (choice == 3) {
            SnapshotProcess list[MAX_PROCESSES];
            int count = proc_snapshot_copy(&ctx->processes, list, MAX_PROCESSES);
            printf("\nProcesses (%d):\n", count);
            for (int i = 0; i < count; i++) {
                printf("  PID=%d  size=%d KB  state=%s  start=%d\n",
                       list[i].pid, list[i].size,
                       proc_state_to_string(list[i].state), list[i].start);
            }
        } else if (choice == 4) {
            int pid = 0;
            if (!read_int_line("Enter PID to terminate (> 0): ", &pid) || pid <= 0) {
                printf("Invalid PID.\n");
                continue;
            }
            int freed = pool_free_ex(&ctx->pool, pid);
            int term_rc = proc_terminate(&ctx->processes, pid);
            if (freed > 0 || term_rc == 0) {
                printf("Terminated P%d (%d block(s) freed and coalesced).\n", pid, freed);
            } else {
                printf("No such process P%d.\n", pid);
            }
        } else if (choice == 5) {
            int moved = pool_compact_ex(&ctx->pool);
            proc_table_refresh_addresses(&ctx->processes, &ctx->pool);
            printf("Compaction complete: %d block(s) relocated.\n", moved);
            print_cli_snapshot(ctx);
        } else if (choice == 6) {
            int enabled = 0;
            if (!read_int_line("Auto-compact (0=off, 1=on): ", &enabled) ||
                (enabled != 0 && enabled != 1)) {
                printf("Invalid choice.\n");
                continue;
            }
            pool_set_auto_compact(&ctx->pool, enabled);
            printf("Auto-compaction %s.\n", enabled ? "enabled" : "disabled");
        } else if (choice == 7) {
            int pchoice = 0;
            if (!read_int_line("Policy (1=First Fit, 2=Best Fit, 3=Worst Fit): ", &pchoice) ||
                pchoice < 1 || pchoice > 3) {
                printf("Invalid policy choice.\n");
                continue;
            }
            Policy pol = (pchoice == 1) ? FIRST_FIT : (pchoice == 2 ? BEST_FIT : WORST_FIT);
            pool_set_policy(&ctx->pool, pol);
            printf("Policy switched to %s.\n", policy_to_string(pol));
        } else if (choice == 8) {
            int schoice = 0;
            if (!read_int_line("Scenario (1=L1, 2=L2, 3=L3, 4=L4, 5=L5, 6=L5-s06, 7=L6, 8=L7): ", &schoice) ||
                (schoice < 1 || schoice > 8)) {
                printf("Invalid scenario choice.\n");
                continue;
            }
            const char *sid = (schoice == 1) ? "L1"
                            : (schoice == 2) ? "L2"
                            : (schoice == 3) ? "L3"
                            : (schoice == 4) ? "L4"
                            : (schoice == 5) ? "L5"
                            : (schoice == 6) ? "L5-s06"
                            : (schoice == 7) ? "L6" : "L7";
            threads_wait_idle(ctx);
            (void)queue_reset_cap(&ctx->queue, (schoice == 7) ? 3 : QUEUE_CAP);
            if (pool_load_scenario(&ctx->pool, sid) == 0) {
                proc_table_sync_from_pool(&ctx->processes, &ctx->pool);
                printf("Loaded scenario %s.\n", sid);
                print_cli_snapshot(ctx);
            } else {
                printf("Failed to load scenario %s.\n", sid);
            }
        } else if (choice == 9) {
            int new_size = 0;
            if (!read_int_line("Enter pool size in KB (e.g. 1000): ", &new_size) ||
                new_size <= 0 || new_size > 1000000) {
                printf("Invalid size. Must be between 1 and 1000000 KB.\n");
                continue;
            }
            Policy pol = ctx->pool.policy;
            threads_wait_idle(ctx);
            if (pool_reset(&ctx->pool, new_size, pol) != 0) {
                fprintf(stderr, "Error: failed to reset pool.\n");
                return -1;
            }
            proc_table_sync_from_pool(&ctx->processes, &ctx->pool);
            printf("Pool reset to %d KB (%s).\n", new_size, policy_to_string(pol));
        } else if (choice == 10) {
            printf("Exiting CLI.\n");
            break;
        } else {
            printf("Unknown option: %d\n", choice);
        }
    }
    return 0;
}
