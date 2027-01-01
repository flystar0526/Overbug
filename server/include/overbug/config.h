#ifndef OVERBUG_SERVER_CONFIG_H
#define OVERBUG_SERVER_CONFIG_H

#include <stdbool.h>

// ---------------------------------------------------------------------------
// Types
// ---------------------------------------------------------------------------

enum ob_config_status {
    OB_CONFIG_OK = 0,
    OB_CONFIG_HELP,
    OB_CONFIG_ERROR,
};

struct ob_config {
    int players;
    int input_port;
    int display_port;
    const char *display_host;
    bool pin_cpus;
    int game_cpu;
    int tx_cpu;
};

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

void ob_config_defaults(struct ob_config *cfg);

/*
 * Parses CLI options into cfg without terminating the process on error.
 * Accepts --players, --cpus (CPU or GAME,TX), --input-port, --display-host,
 * --display-port, and --help.
 */
enum ob_config_status ob_config_parse(int argc, char **argv, struct ob_config *cfg);

#endif /* OVERBUG_SERVER_CONFIG_H */
