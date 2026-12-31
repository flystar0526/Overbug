#include "overbug/config.h"

#include <errno.h>
#include <sched.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "overbug/protocol.h"

// ---------------------------------------------------------------------------
// Internal Helpers
// ---------------------------------------------------------------------------

static bool parse_int_range(const char *text, int low, int high, const char *flag, int *out_value) {
    if (text == NULL || *text == '\0') {
        fprintf(stderr, "Invalid %s: empty value\n", flag);
        return false;
    }

    char *end = NULL;
    errno = 0;
    long parsed = strtol(text, &end, 10);
    if (errno != 0 || *end != '\0' || parsed < low || parsed > high) {
        fprintf(stderr, "Invalid %s: %s (expected %d..%d)\n", flag, text, low, high);
        return false;
    }

    *out_value = (int)parsed;
    return true;
}

static bool parse_cpu_id(const char *start, size_t len, int *out_cpu) {
    if (len == 0U || len >= 16U) {
        return false;
    }

    char buf[16];
    memcpy(buf, start, len);
    buf[len] = '\0';
    if (buf[0] < '0' || buf[0] > '9') {
        return false;
    }

    char *end = NULL;
    errno = 0;
    long parsed = strtol(buf, &end, 10);
    if (errno != 0 || *end != '\0' || parsed < 0 || parsed >= CPU_SETSIZE) {
        return false;
    }

    *out_cpu = (int)parsed;
    return true;
}

static bool parse_cpus(const char *text, struct ob_config *cfg) {
    if (text == NULL || *text == '\0') {
        fprintf(stderr, "Invalid --cpus: empty value\n");
        return false;
    }

    const char *comma = strchr(text, ',');
    if (comma == NULL) {
        int cpu = -1;
        if (!parse_cpu_id(text, strlen(text), &cpu)) {
            fprintf(stderr, "Invalid --cpus: %s (expected CPU or GAME,TX in 0..%d)\n", text,
                    CPU_SETSIZE - 1);
            return false;
        }
        cfg->pin_cpus = true;
        cfg->game_cpu = cpu;
        cfg->tx_cpu = cpu;
        return true;
    }

    if (strchr(comma + 1, ',') != NULL) {
        fprintf(stderr, "Invalid --cpus: %s (expected CPU or GAME,TX)\n", text);
        return false;
    }

    int game_cpu = -1;
    int tx_cpu = -1;
    if (!parse_cpu_id(text, (size_t)(comma - text), &game_cpu) ||
        !parse_cpu_id(comma + 1, strlen(comma + 1), &tx_cpu)) {
        fprintf(stderr, "Invalid --cpus: %s (expected CPU or GAME,TX in 0..%d)\n", text,
                CPU_SETSIZE - 1);
        return false;
    }

    cfg->pin_cpus = true;
    cfg->game_cpu = game_cpu;
    cfg->tx_cpu = tx_cpu;
    return true;
}

static void print_usage(const char *program) {
    printf("Usage: %s [--players 1..4] [--cpus CPU | GAME,TX] [--input-port %d]\n"
           "          [--display-host %s] [--display-port %d]\n",
           program, OB_DEFAULT_INPUT_PORT, OB_DEFAULT_DISPLAY_HOST, OB_DEFAULT_DISPLAY_PORT);
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

void ob_config_defaults(struct ob_config *cfg) {
    cfg->players = OB_MAX_PLAYERS;
    cfg->input_port = OB_DEFAULT_INPUT_PORT;
    cfg->display_port = OB_DEFAULT_DISPLAY_PORT;
    cfg->display_host = OB_DEFAULT_DISPLAY_HOST;
    cfg->pin_cpus = false;
    cfg->game_cpu = -1;
    cfg->tx_cpu = -1;
}

enum ob_config_status ob_config_parse(int argc, char **argv, struct ob_config *cfg) {
    ob_config_defaults(cfg);

    for (int i = 1; i < argc; ++i) {
        const char *flag = argv[i];

        if (strcmp(flag, "--help") == 0) {
            print_usage(argv[0]);
            return OB_CONFIG_HELP;
        }
        if (i + 1 >= argc) {
            fprintf(stderr, "Missing value for %s\n", flag);
            return OB_CONFIG_ERROR;
        }
        const char *value = argv[++i];

        if (strcmp(flag, "--players") == 0) {
            if (!parse_int_range(value, 1, OB_MAX_PLAYERS, flag, &cfg->players)) {
                return OB_CONFIG_ERROR;
            }
        } else if (strcmp(flag, "--cpus") == 0) {
            if (!parse_cpus(value, cfg)) {
                return OB_CONFIG_ERROR;
            }
        } else if (strcmp(flag, "--input-port") == 0) {
            if (!parse_int_range(value, 1, 65535, flag, &cfg->input_port)) {
                return OB_CONFIG_ERROR;
            }
        } else if (strcmp(flag, "--display-port") == 0) {
            if (!parse_int_range(value, 1, 65535, flag, &cfg->display_port)) {
                return OB_CONFIG_ERROR;
            }
        } else if (strcmp(flag, "--display-host") == 0) {
            cfg->display_host = value;
        } else {
            fprintf(stderr, "Unknown option: %s (try --help)\n", flag);
            return OB_CONFIG_ERROR;
        }
    }

    return OB_CONFIG_OK;
}
