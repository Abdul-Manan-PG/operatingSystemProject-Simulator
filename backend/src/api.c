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
        if (!cJSON_IsNumber(size_item) || size_item->valueint <= 0 ||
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

    /* Phase 0: reset pool safely (single consumer thread starts in Phase 5). */
    pool_destroy(&ctx->pool);
    if (pool_init(&ctx->pool, size, pol) != 0) {
        send_error(c, 500, "INTERNAL", "Failed to reinitialize memory pool");
        return;
    }

    emit_event(&ctx->events, EV_STATS_UPDATED, 0,
               "{\"used\":0,\"freeBlocks\":1}");
    handle_get_snapshot(c, ctx);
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
    cJSON_Delete(body);

    pool_set_unsafe(&ctx->pool, enabled);

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddBoolToObject(resp, "unsafe", enabled != 0);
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

    /* Phase 1–7 endpoints declared in docs/context.md §6 */
    if ((is_method(hm, "POST") && mg_match(hm->uri, mg_str("/api/process"), NULL)) ||
        (is_method(hm, "DELETE") && mg_match(hm->uri, mg_str("/api/process/*"), NULL)) ||
        (is_method(hm, "GET") && mg_match(hm->uri, mg_str("/api/processes"), NULL)) ||
        (is_method(hm, "POST") && mg_match(hm->uri, mg_str("/api/compact"), NULL)) ||
        (is_method(hm, "POST") && mg_match(hm->uri, mg_str("/api/scenario/*"), NULL)) ||
        (is_method(hm, "POST") && mg_match(hm->uri, mg_str("/api/compare"), NULL))) {
        send_error(c, 501, "NOT_IMPLEMENTED",
                   "Endpoint is scheduled for a later phase (Phase 0 skeleton)");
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

    printf("Memory Allocation & Synchronization Simulator — CLI Fallback (Phase 0)\n");
    while (ctx->stop_flag == NULL || !(*ctx->stop_flag)) {
        printf("\nMenu:\n");
        printf("  1. Show snapshot\n");
        printf("  2. Reset pool\n");
        printf("  3. Quit\n");

        int choice = 0;
        if (!read_int_line("Select option: ", &choice)) {
            if (feof(stdin)) {
                break;
            }
            printf("Invalid input. Please enter a number (1-3).\n");
            continue;
        }

        if (choice == 1) {
            print_cli_snapshot(ctx);
        } else if (choice == 2) {
            int new_size = 0;
            if (!read_int_line("Enter pool size in KB (e.g. 1000): ", &new_size) ||
                new_size <= 0 || new_size > 1000000) {
                printf("Invalid size. Must be between 1 and 1000000 KB.\n");
                continue;
            }
            Policy pol = ctx->pool.policy;
            pool_destroy(&ctx->pool);
            if (pool_init(&ctx->pool, new_size, pol) != 0) {
                fprintf(stderr, "Error: failed to reset pool.\n");
                return -1;
            }
            printf("Pool reset to %d KB (%s).\n", new_size, policy_to_string(pol));
        } else if (choice == 3) {
            printf("Exiting CLI.\n");
            break;
        } else {
            printf("Unknown option: %d\n", choice);
        }
    }
    return 0;
}
