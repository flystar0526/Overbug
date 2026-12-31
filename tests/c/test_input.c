#include "overbug/game.h"
#include "overbug/input.h"
#include "test_runner.h"

// ---------------------------------------------------------------------------
// Rising-Edge ACTION Queue Tests
// ---------------------------------------------------------------------------

static void test_input_queues_rising_edge_only_and_survives_release(void) {
    struct ob_input_state in;
    ob_input_init(&in);

    /* Holding ACTION across repeated packets only produces a single rising edge. */
    ob_input_apply_packet(&in, 2, 1, OB_BTN_ACTION, 100ULL);
    ob_input_apply_packet(&in, 2, 1, OB_BTN_ACTION, 120ULL);
    ob_input_apply_packet(&in, 2, 1, OB_BTN_ACTION | OB_BTN_RIGHT, 140ULL);
    /* Releasing before the tick still preserves the queued rising-edge press. */
    ob_input_apply_packet(&in, 2, 1, 0U, 160ULL);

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
    ob_input_apply_packet(&in, 3, 2, OB_BTN_ACTION, 100ULL);
    ob_input_apply_packet(&in, 3, 1, OB_BTN_ACTION, 110ULL);
    ob_input_apply_packet(&in, 3, 1, 0U, 120ULL);
    ob_input_apply_packet(&in, 3, 1, OB_BTN_ACTION, 130ULL);
    ob_input_apply_packet(&in, 3, 3, OB_BTN_ACTION, 140ULL);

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

    ob_input_apply_packet(&in, 2, 0, OB_BTN_ACTION, 100ULL);
    ob_input_apply_packet(&in, 2, 3, OB_BTN_ACTION, 100ULL);
    OB_ASSERT_EQ_INT(0, (int)in.action_count);

    /* Rapid taps from P1 deduplicate to 1 slot and never crowd out P2. */
    for (int i = 0; i < 100; ++i) {
        ob_input_apply_packet(&in, 2, 1, OB_BTN_ACTION, 200ULL + (uint64_t)i);
        ob_input_apply_packet(&in, 2, 1, 0U, 200ULL + (uint64_t)i);
    }
    ob_input_apply_packet(&in, 2, 2, OB_BTN_ACTION, 400ULL);
    OB_ASSERT_EQ_INT(2, (int)in.action_count);

    int actors[OB_MAX_PLAYERS];
    size_t count = ob_input_pop_tick_actions(&in, actors, OB_MAX_PLAYERS);
    OB_ASSERT_EQ_INT(2, (int)count);
    OB_ASSERT_EQ_INT(0, actors[0]);
    OB_ASSERT_EQ_INT(1, actors[1]);
}

// ---------------------------------------------------------------------------
// Per-Player Watchdog Tests
// ---------------------------------------------------------------------------

static void test_input_watchdog_expires_held_mask_and_queued_action_after_timeout(void) {
    struct ob_game game;
    struct ob_input_state in;
    ob_game_init(&game, 2);
    ob_input_init(&in);

    ob_input_apply_packet(&in, 2, 1, OB_BTN_RIGHT | OB_BTN_ACTION, 1000ULL);
    ob_input_sync_to_game(&in, &game);
    OB_ASSERT_EQ_INT((int)(OB_BTN_RIGHT | OB_BTN_ACTION), (int)game.players[0].input_mask);

    /* Exactly at 500 ms elapsed, the watchdog has not expired yet. */
    ob_input_expire_stale(&in, 2, 1000ULL + OB_INPUT_WATCHDOG_MS, OB_INPUT_WATCHDOG_MS);
    ob_input_sync_to_game(&in, &game);
    OB_ASSERT_EQ_INT((int)(OB_BTN_RIGHT | OB_BTN_ACTION), (int)game.players[0].input_mask);
    OB_ASSERT_EQ_INT(1, (int)in.action_count);

    /* Strictly past 500 ms, both held buttons and queued ACTION presses clear. */
    ob_input_expire_stale(&in, 2, 1000ULL + OB_INPUT_WATCHDOG_MS + 1ULL, OB_INPUT_WATCHDOG_MS);
    ob_input_sync_to_game(&in, &game);
    OB_ASSERT_EQ_INT(0, (int)game.players[0].input_mask);
    OB_ASSERT_EQ_INT(0, (int)in.mask[0]);

    int actors[OB_MAX_PLAYERS];
    OB_ASSERT_EQ_INT(0, (int)ob_input_pop_tick_actions(&in, actors, OB_MAX_PLAYERS));

    /* Reconnecting later with ACTION held produces a clean rising-edge press. */
    ob_input_apply_packet(&in, 2, 1, OB_BTN_ACTION, 2000ULL);
    OB_ASSERT_EQ_INT(1, (int)ob_input_pop_tick_actions(&in, actors, OB_MAX_PLAYERS));
    OB_ASSERT_EQ_INT(0, actors[0]);
}

static void test_input_watchdog_isolates_players_when_other_player_has_queued_action(void) {
    struct ob_game game;
    struct ob_input_state in;
    ob_game_init(&game, 2);
    ob_input_init(&in);

    /* Player 1 goes silent after t=100 while holding RIGHT and queueing ACTION. */
    ob_input_apply_packet(&in, 2, 1, OB_BTN_RIGHT | OB_BTN_ACTION, 100ULL);
    ob_input_sync_to_game(&in, &game);

    /* Player 2 stays active at t=450 with held LEFT and a queued ACTION press. */
    ob_input_apply_packet(&in, 2, 2, OB_BTN_LEFT | OB_BTN_ACTION, 450ULL);
    ob_input_sync_to_game(&in, &game);

    /* At t=601, P1 is stale (501 ms > 500 ms) while P2 is fresh (151 ms <= 500 ms). */
    ob_input_expire_stale(&in, 2, 601ULL, OB_INPUT_WATCHDOG_MS);
    ob_input_sync_to_game(&in, &game);

    OB_ASSERT_EQ_INT(0, (int)game.players[0].input_mask);
    OB_ASSERT_EQ_INT((int)(OB_BTN_LEFT | OB_BTN_ACTION), (int)game.players[1].input_mask);

    /* Only P2's queued ACTION remains; P1's stale queued ACTION was purged. */
    int actors[OB_MAX_PLAYERS];
    size_t count = ob_input_pop_tick_actions(&in, actors, OB_MAX_PLAYERS);
    OB_ASSERT_EQ_INT(1, (int)count);
    OB_ASSERT_EQ_INT(1, actors[0]);
}

// ---------------------------------------------------------------------------
// Test Suite Entrypoint
// ---------------------------------------------------------------------------

void ob_run_input_tests(void) {
    OB_RUN_TEST(test_input_queues_rising_edge_only_and_survives_release);
    OB_RUN_TEST(test_input_deduplicates_per_player_per_tick_in_arrival_order);
    OB_RUN_TEST(test_input_ignores_invalid_player_and_never_starves_others);
    OB_RUN_TEST(test_input_watchdog_expires_held_mask_and_queued_action_after_timeout);
    OB_RUN_TEST(test_input_watchdog_isolates_players_when_other_player_has_queued_action);
}
