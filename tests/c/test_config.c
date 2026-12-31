#include "overbug/config.h"
#include "test_runner.h"

// ---------------------------------------------------------------------------
// CLI Configuration & CPU Affinity Parsing Tests
// ---------------------------------------------------------------------------

static void test_config_defaults_leave_cpu_pinning_disabled(void) {
    struct ob_config cfg;
    char *argv[] = {"overbug-server"};

    enum ob_config_status status = ob_config_parse(1, argv, &cfg);
    OB_ASSERT_EQ_INT(OB_CONFIG_OK, status);
    OB_ASSERT(!cfg.pin_cpus);
    OB_ASSERT_EQ_INT(-1, cfg.game_cpu);
    OB_ASSERT_EQ_INT(-1, cfg.tx_cpu);
}

static void test_config_parses_single_shared_cpu(void) {
    struct ob_config cfg;
    char *argv[] = {"overbug-server", "--cpus", "2"};

    enum ob_config_status status = ob_config_parse(3, argv, &cfg);
    OB_ASSERT_EQ_INT(OB_CONFIG_OK, status);
    OB_ASSERT(cfg.pin_cpus);
    OB_ASSERT_EQ_INT(2, cfg.game_cpu);
    OB_ASSERT_EQ_INT(2, cfg.tx_cpu);
}

static void test_config_parses_game_and_tx_cpu_pair(void) {
    struct ob_config cfg;
    char *argv[] = {"overbug-server", "--players", "2", "--cpus", "0,3"};

    enum ob_config_status status = ob_config_parse(5, argv, &cfg);
    OB_ASSERT_EQ_INT(OB_CONFIG_OK, status);
    OB_ASSERT_EQ_INT(2, cfg.players);
    OB_ASSERT(cfg.pin_cpus);
    OB_ASSERT_EQ_INT(0, cfg.game_cpu);
    OB_ASSERT_EQ_INT(3, cfg.tx_cpu);
}

static void test_config_rejects_invalid_cpu_specs(void) {
    static const char *const k_invalid_specs[] = {
        "", ",", ",1", "0,", "0,1,2", "-1", "0,-1", "+0", " 0", "0, 1", "abc", "0,1x", "1024",
    };

    for (size_t i = 0; i < sizeof(k_invalid_specs) / sizeof(k_invalid_specs[0]); ++i) {
        struct ob_config cfg;
        char *argv[] = {"overbug-server", "--cpus", (char *)k_invalid_specs[i]};
        enum ob_config_status status = ob_config_parse(3, argv, &cfg);
        OB_ASSERT_EQ_INT(OB_CONFIG_ERROR, status);
    }

    struct ob_config cfg;
    char *missing_value[] = {"overbug-server", "--cpus"};
    OB_ASSERT_EQ_INT(OB_CONFIG_ERROR, ob_config_parse(2, missing_value, &cfg));
}

// ---------------------------------------------------------------------------
// Test Suite Entrypoint
// ---------------------------------------------------------------------------

void ob_run_config_tests(void) {
    OB_RUN_TEST(test_config_defaults_leave_cpu_pinning_disabled);
    OB_RUN_TEST(test_config_parses_single_shared_cpu);
    OB_RUN_TEST(test_config_parses_game_and_tx_cpu_pair);
    OB_RUN_TEST(test_config_rejects_invalid_cpu_specs);
}
