#include "overbug/input.h"
#include "test_runner.h"

// ---------------------------------------------------------------------------
// Rising-Edge ACTION Queue Tests
// ---------------------------------------------------------------------------

static void test_input_queues_rising_edge_only_and_survives_release(void) {
    struct ob_input_state in;
    ob_input_init(&in);

    /* Holding ACTION across repeated packets only produces a single rising edge. */
    ob_input_apply_packet(&in, 2, 1, OB_BTN_ACTION);
    ob_input_apply_packet(&in, 2, 1, OB_BTN_ACTION);
    ob_input_apply_packet(&in, 2, 1, OB_BTN_ACTION | OB_BTN_RIGHT);
    /* Releasing before the tick still preserves the queued rising-edge press. */
    ob_input_apply_packet(&in, 2, 1, 0U);

    int actors[OB_MAX_PLAYERS];
    size_t count = ob_input_pop_tick_actions(&in, actors, OB_MAX_PLAYERS);
    OB_ASSERT_EQ_INT(1, (int)count);
    OB_ASSERT_EQ_INT(0, actors[0]);

    /* Subsequent tick has no remaining queued actions. */
    OB_ASSERT_EQ_INT(0, (int)ob_input_pop_tick_actions(&in, actors, OB_MAX_PLAYERS));
}

static void test_input_deduplicates_per_player_per_tick_in_arrival_order(void) {
    struct ob_input_state in;
    ob_input_init(&in);

    /* P2 presses once, P1 taps twice, P3 presses once — all before the next tick. */
    ob_input_apply_packet(&in, 3, 2, OB_BTN_ACTION);
    ob_input_apply_packet(&in, 3, 1, OB_BTN_ACTION);
    ob_input_apply_packet(&in, 3, 1, 0U);
    ob_input_apply_packet(&in, 3, 1, OB_BTN_ACTION);
    ob_input_apply_packet(&in, 3, 3, OB_BTN_ACTION);

    /* Tick 1 emits P2, P1, P3 in arrival order and clears the queue (extra P1 tap dropped). */
    int actors[OB_MAX_PLAYERS];
    size_t count = ob_input_pop_tick_actions(&in, actors, OB_MAX_PLAYERS);
    OB_ASSERT_EQ_INT(3, (int)count);
    OB_ASSERT_EQ_INT(1, actors[0]);
    OB_ASSERT_EQ_INT(0, actors[1]);
    OB_ASSERT_EQ_INT(2, actors[2]);

    /* Tick 2 is empty; P1's second tap within the same tick does not carry over. */
    OB_ASSERT_EQ_INT(0, (int)ob_input_pop_tick_actions(&in, actors, OB_MAX_PLAYERS));
}

static void test_input_ignores_invalid_player_and_never_starves_others(void) {
    struct ob_input_state in;
    ob_input_init(&in);

    ob_input_apply_packet(&in, 2, 0, OB_BTN_ACTION);
    ob_input_apply_packet(&in, 2, 3, OB_BTN_ACTION);
    OB_ASSERT_EQ_INT(0, (int)in.action_count);

    /* Rapid taps from P1 deduplicate to 1 slot and never crowd out P2. */
    for (int i = 0; i < 100; ++i) {
        ob_input_apply_packet(&in, 2, 1, OB_BTN_ACTION);
        ob_input_apply_packet(&in, 2, 1, 0U);
    }
    ob_input_apply_packet(&in, 2, 2, OB_BTN_ACTION);
    OB_ASSERT_EQ_INT(2, (int)in.action_count);

    int actors[OB_MAX_PLAYERS];
    size_t count = ob_input_pop_tick_actions(&in, actors, OB_MAX_PLAYERS);
    OB_ASSERT_EQ_INT(2, (int)count);
    OB_ASSERT_EQ_INT(0, actors[0]);
    OB_ASSERT_EQ_INT(1, actors[1]);
}

// ---------------------------------------------------------------------------
// Test Suite Entrypoint
// ---------------------------------------------------------------------------

void ob_run_input_tests(void) {
    OB_RUN_TEST(test_input_queues_rising_edge_only_and_survives_release);
    OB_RUN_TEST(test_input_deduplicates_per_player_per_tick_in_arrival_order);
    OB_RUN_TEST(test_input_ignores_invalid_player_and_never_starves_others);
}
