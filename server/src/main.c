#include "overbug/config.h"
#include "overbug/runtime.h"

int main(int argc, char **argv) {
    struct ob_config cfg;
    enum ob_config_status status = ob_config_parse(argc, argv, &cfg);

    if (status == OB_CONFIG_HELP) {
        return 0;
    }
    if (status != OB_CONFIG_OK) {
        return 2;
    }
    return ob_runtime_run(&cfg);
}
