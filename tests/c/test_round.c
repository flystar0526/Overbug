#include "overbug/game.h"
#include "overbug/input.h"
#include "overbug/runtime.h"
#include "overbug/station.h"
#include "test_runner.h"

// ---------------------------------------------------------------------------
// Test Helpers
// ---------------------------------------------------------------------------

static struct ob_station *find_station(struct ob_game *game, const char *id) {
    for (int i = 0; i < game->station_count; ++i) {
        if (strcmp(game->stations[i].id, id) == 0) {
            return &game->stations[i];
        }
    }
    return NULL;
}

// ---------------------------------------------------------------------------
// Timed Round Expiration & Freeze Tests
// ---------------------------------------------------------------------------

static void test_round_counts_down_and_freezes_simulation_at_game_over(void) {
    struct ob_game game;
    ob_game_init(&game, 2);

    OB_ASSERT_EQ_INT(OB_ROUND_MS, game.remaining_ms);
    OB_ASSERT(!game.game_over);
    OB_ASSERT_EQ_INT(1, game.round_id);

    /* Advance 3599 ticks (179,950 ms) -> 50 ms remaining, still active. */
    for (int tick = 0; tick < (OB_ROUND_MS / OB_STEP_MS) - 1; ++tick) {
        OB_ASSERT(!ob_game_step(&game, OB_STEP_MS));
    }
    OB_ASSERT_EQ_INT(OB_STEP_MS, game.remaining_ms);
    OB_ASSERT(!game.game_over);

    /* Put player 1 dashing, welder_1 active with player 2 soldering, and verifier_1 active. */
    game.players[0].x = 560.0f;
    game.players[0].y = 370.0f;
    game.players[0].input_mask = OB_BTN_RIGHT | OB_BTN_SOLDER;

    struct ob_station *welder = find_station(&game, "welder_1");
    struct ob_station *verifier = find_station(&game, "verifier_1");
    OB_ASSERT(welder != NULL && verifier != NULL);

    welder->state.welder.has_board = true;
    welder->state.welder.board = ob_board_make_raw(1);
    welder->state.welder.board.state = OB_BOARD_SOLDERING;
    welder->state.welder.has_pending_material = true;
    welder->state.welder.pending_material = OB_COMP_RESISTOR;
    welder->state.welder.remaining_ms = OB_SOLDER_MS;

    game.players[1].x = welder->bounds.x + welder->bounds.w * 0.5f;
    game.players[1].y = welder->bounds.y - 24.0f;
    game.players[1].input_mask = OB_BTN_SOLDER;

    verifier->state.verifier.has_board = true;
    verifier->state.verifier.board = ob_board_make_raw(2);
    verifier->state.verifier.board.state = OB_BOARD_READY_TO_TEST;
    verifier->state.verifier.remaining_ms = OB_INSPECTION_MS;

    /* Final tick (tick 3600) expires the Round, sets game_over, and clears dashing. */
    OB_ASSERT(!ob_game_step(&game, OB_STEP_MS));
    OB_ASSERT_EQ_INT(0, game.remaining_ms);
    OB_ASSERT(game.game_over);
    OB_ASSERT(!game.players[0].dashing);
    OB_ASSERT(!game.players[1].dashing);

    /* Snapshot frozen state, then attempt movement, actions, and extra ticks. */
    float frozen_p0_x = game.players[0].x;
    float frozen_p0_y = game.players[0].y;
    int frozen_p0_stamina = game.players[0].stamina_ms;
    int frozen_welder_ms = welder->state.welder.remaining_ms;
    int frozen_verifier_ms = verifier->state.verifier.remaining_ms;

    game.players[0].input_mask = OB_BTN_RIGHT | OB_BTN_SOLDER;
    game.players[1].input_mask = OB_BTN_SOLDER;
    ob_game_apply_action(&game, 0);
    ob_game_apply_action(&game, 1);

    for (int tick = 0; tick < 20; ++tick) {
        OB_ASSERT(!ob_game_step(&game, OB_STEP_MS));
    }

    OB_ASSERT_EQ_INT(0, game.remaining_ms);
    OB_ASSERT(game.game_over);
    OB_ASSERT_NEAR(frozen_p0_x, game.players[0].x, 0.001f);
    OB_ASSERT_NEAR(frozen_p0_y, game.players[0].y, 0.001f);
    OB_ASSERT_EQ_INT(frozen_p0_stamina, game.players[0].stamina_ms);
    OB_ASSERT(!game.players[0].dashing);
    OB_ASSERT_EQ_INT(frozen_welder_ms, welder->state.welder.remaining_ms);
    OB_ASSERT_EQ_INT(frozen_verifier_ms, verifier->state.verifier.remaining_ms);
    OB_ASSERT_EQ_INT(OB_ITEM_NONE, game.players[0].held.kind);
}

// ---------------------------------------------------------------------------
// Edge-Triggered Round Restart Tests
// ---------------------------------------------------------------------------

static void test_round_restart_ignores_continuous_hold_and_resets_state_on_repress(void) {
    struct ob_game game;
    ob_game_init(&game, 2);

    /* Mutate state across players, counters, and stations before expiration. */
    game.score = 45;
    game.completed = 2;
    game.recycled = 3;
    game.players[0].x = 400.0f;
    game.players[0].y = 300.0f;
    game.players[0].stamina_ms = 200;
    game.players[0].exhausted = true;
    game.players[0].held = ob_item_material(OB_COMP_CAPACITOR);

    struct ob_station *table = find_station(&game, "table_1");
    struct ob_station *welder = find_station(&game, "welder_1");
    OB_ASSERT(table != NULL && welder != NULL);
    table->state.table.item = ob_item_material(OB_COMP_INDUCTOR);
    welder->state.welder.has_board = true;
    welder->state.welder.board = ob_board_make_raw(9);

    /* Player 1 holds ACTION + SOLDER continuously across Round expiration. */
    game.remaining_ms = OB_STEP_MS;
    game.players[0].input_mask = OB_BTN_ACTION | OB_BTN_SOLDER;
    game.players[1].input_mask = 0U;

    OB_ASSERT(!ob_game_step(&game, OB_STEP_MS));
    OB_ASSERT(game.game_over);
    OB_ASSERT_EQ_INT(1, game.round_id);

    /* Continuing to hold ACTION + SOLDER must NOT restart the Round. */
    for (int tick = 0; tick < 5; ++tick) {
        OB_ASSERT(!ob_game_step(&game, OB_STEP_MS));
        OB_ASSERT(game.game_over);
        OB_ASSERT_EQ_INT(1, game.round_id);
    }

    /* Releasing ACTION (leaving only SOLDER) arms restart without triggering yet. */
    game.players[0].input_mask = OB_BTN_SOLDER;
    OB_ASSERT(!ob_game_step(&game, OB_STEP_MS));
    OB_ASSERT(game.game_over);
    OB_ASSERT_EQ_INT(1, game.round_id);

    /* Pressing ACTION + SOLDER again triggers Round Restart and resets everything. */
    game.players[0].input_mask = OB_BTN_ACTION | OB_BTN_SOLDER;
    OB_ASSERT(ob_game_step(&game, OB_STEP_MS));

    OB_ASSERT(!game.game_over);
    OB_ASSERT_EQ_INT(2, game.round_id);
    OB_ASSERT_EQ_INT(2, game.players_count);
    OB_ASSERT_EQ_INT(OB_ROUND_MS, game.remaining_ms);
    OB_ASSERT_EQ_INT(0, game.score);
    OB_ASSERT_EQ_INT(0, game.completed);
    OB_ASSERT_EQ_INT(0, game.recycled);
    OB_ASSERT_EQ_INT(OB_STATION_COUNT, game.station_count);

    OB_ASSERT_NEAR(560.0f, game.players[0].x, 0.001f);
    OB_ASSERT_NEAR(370.0f, game.players[0].y, 0.001f);
    OB_ASSERT_NEAR(620.0f, game.players[1].x, 0.001f);
    OB_ASSERT_NEAR(370.0f, game.players[1].y, 0.001f);
    OB_ASSERT_EQ_INT(OB_STAMINA_MAX_MS, game.players[0].stamina_ms);
    OB_ASSERT_EQ_INT(OB_STAMINA_MAX_MS, game.players[1].stamina_ms);
    OB_ASSERT(!game.players[0].dashing && !game.players[0].exhausted);
    OB_ASSERT_EQ_INT(0, (int)game.players[0].input_mask);
    OB_ASSERT_EQ_INT(OB_ITEM_NONE, game.players[0].held.kind);

    OB_ASSERT_EQ_INT(OB_ITEM_NONE, table->state.table.item.kind);
    OB_ASSERT(!welder->state.welder.has_board);

    OB_ASSERT_EQ_INT(OB_ORDER_COUNT, game.order_count);
    for (int i = 0; i < OB_ORDER_COUNT; ++i) {
        int sum = game.orders[i].req[0] + game.orders[i].req[1] + game.orders[i].req[2];
        OB_ASSERT_EQ_INT(i + 1, game.orders[i].id);
        OB_ASSERT_EQ_INT(0, game.orders[i].locked_board_id);
        OB_ASSERT(sum >= 1 && sum <= 4);
    }
}

static void test_round_restart_allows_other_armed_player_to_restart(void) {
    struct ob_game game;
    ob_game_init(&game, 2);

    /* Player 1 holds restart across Game Over (unarmed); Player 2 is idle (armed). */
    game.remaining_ms = OB_STEP_MS;
    game.players[0].input_mask = OB_BTN_ACTION | OB_BTN_SOLDER;
    game.players[1].input_mask = 0U;

    OB_ASSERT(!ob_game_step(&game, OB_STEP_MS));
    OB_ASSERT(game.game_over);

    /* Player 2 pressing ACTION + SOLDER restarts immediately even while Player 1 holds. */
    game.players[1].input_mask = OB_BTN_ACTION | OB_BTN_SOLDER;
    OB_ASSERT(ob_game_step(&game, OB_STEP_MS));
    OB_ASSERT(!game.game_over);
    OB_ASSERT_EQ_INT(2, game.round_id);
    OB_ASSERT_EQ_INT(OB_ROUND_MS, game.remaining_ms);
}

// ---------------------------------------------------------------------------
// Catch-Up Loop Break-Out Tests
// ---------------------------------------------------------------------------

static void test_catchup_breaks_out_immediately_on_round_restart(void) {
    struct ob_game game;
    struct ob_input_state inputs;
    uint64_t tick_id = 100ULL;

    ob_game_init(&game, 2);
    ob_input_init(&inputs);

    /* Expire Round 1 cleanly so both players are armed for restart. */
    game.remaining_ms = OB_STEP_MS;
    uint64_t ran = ob_runtime_step_ticks(&game, &inputs, &tick_id, 1ULL);
    OB_ASSERT_EQ_INT(1, (int)ran);
    OB_ASSERT_EQ_INT(101, (int)tick_id);
    OB_ASSERT(game.game_over);

    /* Player 1 sends ACTION + SOLDER right before an 8-tick catch-up wakeup. */
    ob_input_apply_packet(&inputs, 2, 1, OB_BTN_ACTION | OB_BTN_SOLDER, 5000ULL);
    OB_ASSERT_EQ_INT(1, (int)inputs.action_count);

    ran = ob_runtime_step_ticks(&game, &inputs, &tick_id, 8ULL);

    /* Must break out on the restart tick so Round 2 keeps full 180,000 ms remaining. */
    OB_ASSERT_EQ_INT(1, (int)ran);
    OB_ASSERT_EQ_INT(102, (int)tick_id);
    OB_ASSERT(!game.game_over);
    OB_ASSERT_EQ_INT(2, game.round_id);
    OB_ASSERT_EQ_INT(OB_ROUND_MS, game.remaining_ms);

    /* Stale input masks and action queue must be completely cleared. */
    OB_ASSERT_EQ_INT(0, (int)inputs.mask[0]);
    OB_ASSERT_EQ_INT(0, (int)inputs.action_count);
    OB_ASSERT_EQ_INT(0, (int)game.players[0].input_mask);

    /* Continuing to hold ACTION + SOLDER into Round 2 must not fire a fake rising edge. */
    ob_input_apply_packet(&inputs, 2, 1, OB_BTN_ACTION | OB_BTN_SOLDER, 5050ULL);
    OB_ASSERT_EQ_INT(0, (int)inputs.action_count);

    /* Releasing and re-pressing ACTION in Round 2 queues a genuine press. */
    ob_input_apply_packet(&inputs, 2, 1, 0U, 5100ULL);
    ob_input_apply_packet(&inputs, 2, 1, OB_BTN_ACTION, 5150ULL);
    OB_ASSERT_EQ_INT(1, (int)inputs.action_count);
}

static void test_catchup_clamps_to_max_ticks_and_discards_game_over_presses(void) {
    struct ob_game game;
    struct ob_input_state inputs;
    uint64_t tick_id = 0ULL;

    ob_game_init(&game, 1);
    ob_input_init(&inputs);

    /* Excess expirations without restart clamp strictly to OB_MAX_CATCHUP_TICKS (10). */
    uint64_t ran = ob_runtime_step_ticks(&game, &inputs, &tick_id, 25ULL);
    OB_ASSERT_EQ_INT((int)OB_MAX_CATCHUP_TICKS, (int)ran);
    OB_ASSERT_EQ_INT((int)OB_MAX_CATCHUP_TICKS, (int)tick_id);
    OB_ASSERT_EQ_INT(OB_ROUND_MS - (int)OB_MAX_CATCHUP_TICKS * OB_STEP_MS, game.remaining_ms);

    /* Expire Round while holding ACTION + SOLDER: must not restart mid-catch-up. */
    game.remaining_ms = OB_STEP_MS;
    ob_input_apply_packet(&inputs, 1, 1, OB_BTN_ACTION | OB_BTN_SOLDER, 6000ULL);

    ran = ob_runtime_step_ticks(&game, &inputs, &tick_id, 5ULL);
    OB_ASSERT_EQ_INT(5, (int)ran);
    OB_ASSERT(game.game_over);
    OB_ASSERT_EQ_INT(1, game.round_id);
    OB_ASSERT_EQ_INT(0, (int)inputs.action_count);
}

// ---------------------------------------------------------------------------
// Test Suite Entrypoint
// ---------------------------------------------------------------------------

void ob_run_round_tests(void) {
    OB_RUN_TEST(test_round_counts_down_and_freezes_simulation_at_game_over);
    OB_RUN_TEST(test_round_restart_ignores_continuous_hold_and_resets_state_on_repress);
    OB_RUN_TEST(test_round_restart_allows_other_armed_player_to_restart);
    OB_RUN_TEST(test_catchup_breaks_out_immediately_on_round_restart);
    OB_RUN_TEST(test_catchup_clamps_to_max_ticks_and_discards_game_over_presses);
}
