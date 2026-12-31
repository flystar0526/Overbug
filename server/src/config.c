#include "overbug/config.h"

#include <errno.h>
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

static void print_usage(const char *program) {
    printf("Usage: %s [--players 1..4] [--input-port %d]\n"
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
