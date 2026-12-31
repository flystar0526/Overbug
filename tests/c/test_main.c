#include <stdio.h>

#include "test_runner.h"

int ob_test_failures = 0;
int ob_test_count = 0;

int main(void) {
    printf("Running Overbug C unit tests...\n");
    ob_run_config_tests();
    ob_run_world_tests();
    ob_run_order_tests();
    ob_run_station_tests();
    ob_run_dash_tests();
    ob_run_round_tests();
    ob_run_input_tests();
    ob_run_serializer_tests();
    ob_run_mailbox_tests();
    ob_run_reader_device_tests();
    printf("Result: %d tests, %d failures\n", ob_test_count, ob_test_failures);
    return ob_test_failures == 0 ? 0 : 1;
}
