#include "overbug/game.h"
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
// Dash Activation & Context Suppression Tests
// ---------------------------------------------------------------------------

static void test_dash_activates_away_from_active_welder_at_1_8x_speed(void) {
    struct ob_game walk_game;
    struct ob_game dash_game;
    ob_game_init(&walk_game, 1);
    ob_game_init(&dash_game, 1);

    /* Both players start at open floor center (560, 370), away from all stations. */
    float start_x = walk_game.players[0].x;
    walk_game.players[0].input_mask = OB_BTN_RIGHT;
    dash_game.players[0].input_mask = OB_BTN_RIGHT | OB_BTN_SOLDER;

    ob_game_step(&walk_game, OB_STEP_MS);
    ob_game_step(&dash_game, OB_STEP_MS);

    float walk_dx = walk_game.players[0].x - start_x;
    float dash_dx = dash_game.players[0].x - start_x;

    OB_ASSERT_NEAR(OB_PLAYER_SPEED * 0.05f, walk_dx, 0.01f);
    OB_ASSERT_NEAR(walk_dx * 1.8f, dash_dx, 0.01f);
    OB_ASSERT(!walk_game.players[0].dashing);
    OB_ASSERT_EQ_INT(OB_STAMINA_MAX_MS, walk_game.players[0].stamina_ms);

    OB_ASSERT(dash_game.players[0].dashing);
    OB_ASSERT(!dash_game.players[0].exhausted);
    OB_ASSERT_EQ_INT(OB_STAMINA_MAX_MS - OB_STEP_MS, dash_game.players[0].stamina_ms);

    /* An inactive welder (board placed, no pending material) must NOT suppress dash. */
    struct ob_station *welder = find_station(&dash_game, "welder_1");
    OB_ASSERT(welder != NULL);
    welder->state.welder.has_board = true;
    welder->state.welder.board = ob_board_make_raw(1);
    welder->state.welder.board.state = OB_BOARD_SOLDERING;
    welder->state.welder.has_pending_material = false;

    dash_game.players[0].x = welder->bounds.x + welder->bounds.w * 0.5f;
    dash_game.players[0].y = welder->bounds.y - 24.0f;
    dash_game.players[0].stamina_ms = OB_STAMINA_MAX_MS;
    dash_game.players[0].input_mask = OB_BTN_RIGHT | OB_BTN_SOLDER;

    float near_start_x = dash_game.players[0].x;
    ob_game_step(&dash_game, OB_STEP_MS);

    OB_ASSERT(dash_game.players[0].dashing);
    OB_ASSERT_EQ_INT(OB_STAMINA_MAX_MS - OB_STEP_MS, dash_game.players[0].stamina_ms);
    OB_ASSERT_NEAR(walk_dx * 1.8f, dash_game.players[0].x - near_start_x, 0.01f);
}

static void test_dash_suppressed_while_soldering_at_active_welder(void) {
    struct ob_game game;
    ob_game_init(&game, 1);

    struct ob_station *welder = find_station(&game, "welder_1");
    OB_ASSERT(welder != NULL);
    welder->state.welder.has_board = true;
    welder->state.welder.board = ob_board_make_raw(1);
    welder->state.welder.board.state = OB_BOARD_SOLDERING;
    welder->state.welder.has_pending_material = true;
    welder->state.welder.pending_material = OB_COMP_RESISTOR;
    welder->state.welder.remaining_ms = OB_SOLDER_MS;

    /* Stand directly above welder_1 and hold SOLDER + RIGHT (stays adjacent to welder_1). */
    game.players[0].x = welder->bounds.x + welder->bounds.w * 0.5f;
    game.players[0].y = welder->bounds.y - 24.0f;
    game.players[0].input_mask = OB_BTN_RIGHT | OB_BTN_SOLDER;

    float start_x = game.players[0].x;
    ob_game_step(&game, OB_STEP_MS);

    /* Soldering suppresses dash: normal walk speed, full stamina, welder advances. */
    OB_ASSERT(!game.players[0].dashing);
    OB_ASSERT(!game.players[0].exhausted);
    OB_ASSERT_EQ_INT(OB_STAMINA_MAX_MS, game.players[0].stamina_ms);
    OB_ASSERT_NEAR(OB_PLAYER_SPEED * 0.05f, game.players[0].x - start_x, 0.01f);
    OB_ASSERT_EQ_INT(OB_SOLDER_MS - OB_STEP_MS, welder->state.welder.remaining_ms);
}

static void test_opposite_keys_with_solder_do_not_dash_or_drain_stamina(void) {
    struct ob_game game;
    ob_game_init(&game, 1);

    const uint8_t cancelling_masks[] = {
        OB_BTN_LEFT | OB_BTN_RIGHT | OB_BTN_SOLDER,
        OB_BTN_UP | OB_BTN_DOWN | OB_BTN_SOLDER,
        OB_BTN_LEFT | OB_BTN_RIGHT | OB_BTN_UP | OB_BTN_DOWN | OB_BTN_SOLDER,
    };

    float start_x = game.players[0].x;
    float start_y = game.players[0].y;

    for (size_t i = 0; i < sizeof(cancelling_masks) / sizeof(cancelling_masks[0]); ++i) {
        game.players[0].input_mask = cancelling_masks[i];
        for (int tick = 0; tick < 5; ++tick) {
            ob_game_step(&game, OB_STEP_MS);
            OB_ASSERT(!game.players[0].dashing);
            OB_ASSERT(!game.players[0].exhausted);
            OB_ASSERT_EQ_INT(OB_STAMINA_MAX_MS, game.players[0].stamina_ms);
            OB_ASSERT_NEAR(start_x, game.players[0].x, 0.001f);
            OB_ASSERT_NEAR(start_y, game.players[0].y, 0.001f);
        }
    }
}

// ---------------------------------------------------------------------------
// Stamina Exhaustion & Recovery Hysteresis Tests
// ---------------------------------------------------------------------------

static void test_dash_exhaustion_at_zero_and_hysteresis_recovery_at_600ms(void) {
    struct ob_game game;
    ob_game_init(&game, 1);

    /* Alternate left/right every 10 ticks in open space so the player never hits a wall. */
    for (int tick = 0; tick < 39; ++tick) {
        uint8_t dir = ((tick / 10) % 2 == 0) ? OB_BTN_RIGHT : OB_BTN_LEFT;
        game.players[0].input_mask = dir | OB_BTN_SOLDER;
        ob_game_step(&game, OB_STEP_MS);
        OB_ASSERT(game.players[0].dashing);
        OB_ASSERT(!game.players[0].exhausted);
    }
    OB_ASSERT_EQ_INT(50, game.players[0].stamina_ms);

    /* Tick 40 drains the final 50 ms -> stamina hits 0, exhausted=true, dashing=false. */
    game.players[0].input_mask = OB_BTN_LEFT | OB_BTN_SOLDER;
    ob_game_step(&game, OB_STEP_MS);
    OB_ASSERT_EQ_INT(0, game.players[0].stamina_ms);
    OB_ASSERT(game.players[0].exhausted);
    OB_ASSERT(!game.players[0].dashing);

    /* For 23 ticks (575 ms regenerated at 25 ms/tick), dash remains blocked even if SOLDER held. */
    for (int tick = 0; tick < 23; ++tick) {
        uint8_t dir = ((tick / 10) % 2 == 0) ? OB_BTN_RIGHT : OB_BTN_LEFT;
        game.players[0].input_mask = dir | OB_BTN_SOLDER;
        float before_x = game.players[0].x;
        ob_game_step(&game, OB_STEP_MS);

        OB_ASSERT(!game.players[0].dashing);
        OB_ASSERT(game.players[0].exhausted);
        OB_ASSERT_EQ_INT((tick + 1) * 25, game.players[0].stamina_ms);
        OB_ASSERT_NEAR(OB_PLAYER_SPEED * 0.05f, fabsf(game.players[0].x - before_x), 0.01f);
    }
    OB_ASSERT_EQ_INT(575, game.players[0].stamina_ms);

    /* Tick 24 reaches 600 ms -> exhaustion clears. */
    game.players[0].input_mask = OB_BTN_RIGHT | OB_BTN_SOLDER;
    ob_game_step(&game, OB_STEP_MS);
    OB_ASSERT_EQ_INT(600, game.players[0].stamina_ms);
    OB_ASSERT(!game.players[0].exhausted);
    OB_ASSERT(!game.players[0].dashing);

    /* Next tick can dash again immediately at 1.8x speed. */
    float before_dash_x = game.players[0].x;
    game.players[0].input_mask = OB_BTN_RIGHT | OB_BTN_SOLDER;
    ob_game_step(&game, OB_STEP_MS);
    OB_ASSERT(game.players[0].dashing);
    OB_ASSERT(!game.players[0].exhausted);
    OB_ASSERT_EQ_INT(550, game.players[0].stamina_ms);
    OB_ASSERT_NEAR(OB_PLAYER_SPEED * 1.8f * 0.05f, game.players[0].x - before_dash_x, 0.01f);

    /* Idle regeneration clamps cleanly at OB_STAMINA_MAX_MS. */
    game.players[0].input_mask = 0U;
    for (int tick = 0; tick < 100; ++tick) {
        ob_game_step(&game, OB_STEP_MS);
    }
    OB_ASSERT_EQ_INT(OB_STAMINA_MAX_MS, game.players[0].stamina_ms);
    OB_ASSERT(!game.players[0].dashing);
    OB_ASSERT(!game.players[0].exhausted);
}

// ---------------------------------------------------------------------------
// Test Suite Entrypoint
// ---------------------------------------------------------------------------

void ob_run_dash_tests(void) {
    OB_RUN_TEST(test_dash_activates_away_from_active_welder_at_1_8x_speed);
    OB_RUN_TEST(test_dash_suppressed_while_soldering_at_active_welder);
    OB_RUN_TEST(test_opposite_keys_with_solder_do_not_dash_or_drain_stamina);
    OB_RUN_TEST(test_dash_exhaustion_at_zero_and_hysteresis_recovery_at_600ms);
}
