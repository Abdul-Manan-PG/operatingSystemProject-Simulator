#include "memsim.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static volatile sig_atomic_t g_stop_flag = 0;

static void handle_signal(int sig) {
    (void)sig;
    g_stop_flag = 1;
}

static bool parse_positive_int(const char *arg, int min_val, int max_val, int *out) {
    if (arg == NULL || arg[0] == '\0') {
        return false;
    }
    char *end = NULL;
    errno = 0;
    long val = strtol(arg, &end, 10);
    if (errno != 0 || end == arg || *end != '\0' || val < min_val || val > max_val) {
        return false;
    }
    *out = (int)val;
    return true;
}

static void print_usage(const char *prog) {
    printf("Usage: %s [options]\n", prog);
    printf("  --port <1-65535>        HTTP/WebSocket port (default: 8080)\n");
    printf("  --pool <KB>             Initial pool size in KB (default: 1000)\n");
    printf("  --policy <first|best|worst>  Allocation policy (default: first)\n");
    printf("  --seed <N>              Random seed for workloads (default: 42)\n");
    printf("  --cli                   Run terminal CLI fallback instead of HTTP server\n");
    printf("  --demo                  Run the scripted 9-step S-15 demo and exit\n");
    printf("  --help                  Show this help message\n");
}

int main(int argc, char **argv) {
    int port = 8080;
    int pool_size = 1000;
    Policy policy = FIRST_FIT;
    int seed = 42;
    bool cli_mode = false;
    bool demo_mode = false;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0) {
            print_usage(argv[0]);
            return 0;
        } else if (strcmp(argv[i], "--cli") == 0) {
            cli_mode = true;
        } else if (strcmp(argv[i], "--demo") == 0) {
            demo_mode = true;
        } else if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            if (!parse_positive_int(argv[++i], 1, 65535, &port)) {
                fprintf(stderr, "Error: invalid --port value\n");
                return 1;
            }
        } else if (strcmp(argv[i], "--pool") == 0 && i + 1 < argc) {
            if (!parse_positive_int(argv[++i], 1, 1000000, &pool_size)) {
                fprintf(stderr, "Error: invalid --pool value\n");
                return 1;
            }
        } else if (strcmp(argv[i], "--policy") == 0 && i + 1 < argc) {
            if (!policy_from_string(argv[++i], &policy)) {
                fprintf(stderr, "Error: invalid --policy value (use first, best, or worst)\n");
                return 1;
            }
        } else if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) {
            if (!parse_positive_int(argv[++i], 0, 2147483647, &seed)) {
                fprintf(stderr, "Error: invalid --seed value\n");
                return 1;
            }
        } else {
            fprintf(stderr, "Error: unknown or incomplete option '%s'\n", argv[i]);
            print_usage(argv[0]);
            return 1;
        }
    }

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_signal;
    sigemptyset(&sa.sa_mask);
    (void)sigaction(SIGINT, &sa, NULL);
    (void)sigaction(SIGTERM, &sa, NULL);

    SimContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.seed = (unsigned int)seed;
    ctx.stop_flag = &g_stop_flag;

    if (pool_init(&ctx.pool, pool_size, policy) != 0) {
        fprintf(stderr, "Error: pool_init failed\n");
        return 1;
    }
    if (queue_init(&ctx.queue) != 0) {
        fprintf(stderr, "Error: queue_init failed\n");
        pool_destroy(&ctx.pool);
        return 1;
    }
    if (proc_table_init(&ctx.processes) != 0) {
        fprintf(stderr, "Error: proc_table_init failed\n");
        queue_destroy(&ctx.queue);
        pool_destroy(&ctx.pool);
        return 1;
    }
    if (event_bus_init(&ctx.events) != 0) {
        fprintf(stderr, "Error: event_bus_init failed\n");
        proc_table_destroy(&ctx.processes);
        queue_destroy(&ctx.queue);
        pool_destroy(&ctx.pool);
        return 1;
    }
    pool_set_event_bus(&ctx.pool, &ctx.events);
    queue_set_event_bus(&ctx.queue, &ctx.events);

    int rc = 0;
    if (threads_start_allocator(&ctx) != 0) {
        fprintf(stderr, "Error: threads_start_allocator failed\n");
        rc = 1;
    } else if (demo_mode) {
        rc = (api_run_cli_demo(&ctx) == 0) ? 0 : 1;
    } else if (cli_mode) {
        rc = (api_run_cli(&ctx) == 0) ? 0 : 1;
    } else {
        rc = (api_run_server(&ctx, port) == 0) ? 0 : 1;
    }

    event_bus_shutdown(&ctx.events);
    threads_stop_allocator(&ctx);
    event_bus_destroy(&ctx.events);
    proc_table_destroy(&ctx.processes);
    queue_destroy(&ctx.queue);
    pool_destroy(&ctx.pool);

    return rc;
}
