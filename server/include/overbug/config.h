#ifndef OVERBUG_SERVER_CONFIG_H
#define OVERBUG_SERVER_CONFIG_H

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
};

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

void ob_config_defaults(struct ob_config *cfg);
enum ob_config_status ob_config_parse(int argc, char **argv, struct ob_config *cfg);

#endif /* OVERBUG_SERVER_CONFIG_H */
