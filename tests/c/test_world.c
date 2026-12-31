#include "overbug/game.h"
#include "overbug/player.h"
#include "overbug/world.h"
#include "test_runner.h"

// ---------------------------------------------------------------------------
// World Initialization Tests
// ---------------------------------------------------------------------------

static void test_world_initializes_16_glossary_stations(void) {
    struct ob_game game;
    ob_game_init(&game, 2);

    OB_ASSERT_EQ_INT(OB_STATION_COUNT, game.station_count);
    OB_ASSERT_EQ_INT(2, game.players_count);
    OB_ASSERT_EQ_INT(1, game.round_id);

    int verifier_count = 0;
    int bin_count = 0;
    int welder_count = 0;
    int table_count = 0;
    for (int i = 0; i < game.station_count; ++i) {
        const struct ob_station *st = &game.stations[i];
        OB_ASSERT(st->id != NULL);
        OB_ASSERT(st->bounds.w > 0.0f && st->bounds.h > 0.0f);
        if (st->type == OB_STATION_VERIFIER) {
            OB_ASSERT_EQ_STR("verifier", ob_station_type_name(st->type));
            verifier_count++;
        } else if (st->type == OB_STATION_MATERIAL_BIN) {
            bin_count++;
        } else if (st->type == OB_STATION_WELDER) {
            welder_count++;
        } else if (st->type == OB_STATION_TABLE) {
            table_count++;
        }
    }
    OB_ASSERT_EQ_INT(2, verifier_count);
    OB_ASSERT_EQ_INT(3, bin_count);
    OB_ASSERT_EQ_INT(3, welder_count);
    OB_ASSERT_EQ_INT(5, table_count);
}

// ---------------------------------------------------------------------------
// Player Movement & Collision Tests
// ---------------------------------------------------------------------------

static void test_player_movement_clamps_to_floor_bounds(void) {
    struct ob_game game;
    ob_game_init(&game, 1);

    /* Place player near the left floor wall in open space away from bins */
    game.players[0].x = OB_FLOOR_X + OB_PLAYER_RADIUS + 5.0f;
    game.players[0].y = 450.0f;
    game.players[0].input_mask = OB_BTN_LEFT;

    for (int tick = 0; tick < 20; ++tick) {
        ob_game_step(&game, OB_STEP_MS);
    }

    OB_ASSERT_NEAR(OB_FLOOR_X + OB_PLAYER_RADIUS, game.players[0].x, 0.01f);
    OB_ASSERT_NEAR(450.0f, game.players[0].y, 0.01f);
}

static void test_player_cannot_walk_through_station(void) {
    struct ob_game game;
    ob_game_init(&game, 1);

    /* Position directly above welder_1 (x=304..436, y=542..610) and walk down */
    game.players[0].x = 370.0f;
    game.players[0].y = 500.0f;
    game.players[0].input_mask = OB_BTN_DOWN;

    for (int tick = 0; tick < 40; ++tick) {
        ob_game_step(&game, OB_STEP_MS);
    }

    OB_ASSERT(game.players[0].y <= 542.0f - OB_PLAYER_RADIUS + 0.01f);
    OB_ASSERT(
        !ob_world_hits_any_station(&game, game.players[0].x, game.players[0].y, OB_PLAYER_RADIUS));
}

static void test_opposite_keys_produce_zero_movement(void) {
    struct ob_game game;
    ob_game_init(&game, 1);

    float start_x = game.players[0].x;
    float start_y = game.players[0].y;
    game.players[0].input_mask = OB_BTN_LEFT | OB_BTN_RIGHT | OB_BTN_UP | OB_BTN_DOWN;

    ob_game_step(&game, OB_STEP_MS);

    OB_ASSERT_NEAR(start_x, game.players[0].x, 0.001f);
    OB_ASSERT_NEAR(start_y, game.players[0].y, 0.001f);
}

static void test_nearest_station_respects_distance_threshold_and_closeness(void) {
    struct ob_game game;
    ob_game_init(&game, 1);

    /* Center of the floor is well outside OB_INTERACT_DISTANCE of every station. */
    OB_ASSERT(ob_world_nearest_station(&game, 560.0f, 370.0f, OB_INTERACT_DISTANCE) == NULL);

    /* Exactly at OB_INTERACT_DISTANCE from welder_1 top edge (y=542) does not qualify. */
    OB_ASSERT(ob_world_nearest_station(&game, 370.0f, 542.0f - OB_INTERACT_DISTANCE,
                                       OB_INTERACT_DISTANCE) == NULL);

    /* Just inside threshold picks welder_1. */
    struct ob_station *near_welder =
        ob_world_nearest_station(&game, 370.0f, 514.0f, OB_INTERACT_DISTANCE);
    OB_ASSERT(near_welder != NULL);
    OB_ASSERT_EQ_STR("welder_1", near_welder->id);

    /* Between bin_resistor (y=160..222) and bin_capacitor (y=246..308), closer bin wins. */
    struct ob_station *closer_cap =
        ob_world_nearest_station(&game, 200.0f, 240.0f, OB_INTERACT_DISTANCE);
    OB_ASSERT(closer_cap != NULL);
    OB_ASSERT_EQ_STR("bin_capacitor", closer_cap->id);
}

// ---------------------------------------------------------------------------
// Test Suite Entrypoint
// ---------------------------------------------------------------------------

void ob_run_world_tests(void) {
    OB_RUN_TEST(test_world_initializes_16_glossary_stations);
    OB_RUN_TEST(test_player_movement_clamps_to_floor_bounds);
    OB_RUN_TEST(test_player_cannot_walk_through_station);
    OB_RUN_TEST(test_opposite_keys_produce_zero_movement);
    OB_RUN_TEST(test_nearest_station_respects_distance_threshold_and_closeness);
}
