#include "overbug/game.h"
#include "overbug/serializer.h"
#include "test_runner.h"

// ---------------------------------------------------------------------------
// OBST Serialization Tests
// ---------------------------------------------------------------------------

static void test_serializer_emits_self_describing_obst_with_tick_id(void) {
    struct ob_game game;
    ob_game_init(&game, 2);

    char buf[OB_OBST_MAX_BYTES];
    size_t len = 0;

    OB_ASSERT(ob_serialize_obst(&game, 42U, buf, sizeof(buf), &len));
    OB_ASSERT(len > 0);
    OB_ASSERT_EQ_INT('{', buf[0]);
    OB_ASSERT_EQ_INT('}', buf[len - 1]);
    OB_ASSERT_EQ_INT('\0', buf[len]);

    OB_ASSERT(strstr(buf, "\"packet_id\":\"OBST\"") != NULL);
    OB_ASSERT(strstr(buf, "\"tick_id\":42") != NULL);
    OB_ASSERT(strstr(buf, "\"round_id\":1") != NULL);
    OB_ASSERT(strstr(buf, "\"players_count\":2") != NULL);
    OB_ASSERT(strstr(buf, "\"world\":{\"width\":1280.0,\"height\":720.0") != NULL);
    OB_ASSERT(strstr(buf, "\"type\":\"verifier\"") != NULL);
    OB_ASSERT(strstr(buf, "\"id\":\"verifier_1\"") != NULL);
    OB_ASSERT(strstr(buf, "\"id\":\"bin_resistor\"") != NULL);
    OB_ASSERT(strstr(buf, "\"component\":\"resistor\"") != NULL);
    OB_ASSERT(strstr(buf, "protocol_version") == NULL);
    OB_ASSERT(strstr(buf, "verification_computer") == NULL);
}

static void test_serializer_fails_explicitly_on_small_buffer(void) {
    struct ob_game game;
    ob_game_init(&game, 1);

    char tiny[64];
    size_t len = 999;

    OB_ASSERT(!ob_serialize_obst(&game, 1U, tiny, sizeof(tiny), &len));
    OB_ASSERT_EQ_INT(0, (int)len);
    OB_ASSERT(!ob_serialize_obst(&game, 1U, NULL, 1024U, &len));
    OB_ASSERT(!ob_serialize_obst(&game, 1U, tiny, 0U, &len));
}

static void test_serializer_reports_production_progress_held_items_and_orders(void) {
    struct ob_game game;
    ob_game_init(&game, 1);

    /* Put an active welder at 50% progress, an active verifier at 25% progress, and held item. */
    game.score = 35;
    game.completed = 2;
    game.recycled = 1;
    game.players[0].held = ob_item_material(OB_COMP_CAPACITOR);

    for (int i = 0; i < game.station_count; ++i) {
        struct ob_station *st = &game.stations[i];
        if (strcmp(st->id, "welder_1") == 0) {
            st->state.welder.has_board = true;
            st->state.welder.board = ob_board_make_raw(7);
            st->state.welder.board.state = OB_BOARD_SOLDERING;
            st->state.welder.has_pending_material = true;
            st->state.welder.pending_material = OB_COMP_INDUCTOR;
            st->state.welder.remaining_ms = 1000;
        } else if (strcmp(st->id, "verifier_1") == 0) {
            st->state.verifier.has_board = true;
            st->state.verifier.board = ob_board_make_raw(8);
            st->state.verifier.board.state = OB_BOARD_READY_TO_TEST;
            st->state.verifier.remaining_ms = 3000;
        }
    }

    char buf[OB_OBST_MAX_BYTES];
    size_t len = 0;
    OB_ASSERT(ob_serialize_obst(&game, 77U, buf, sizeof(buf), &len));

    OB_ASSERT(strstr(buf, "\"score\":35,\"completed\":2,\"recycled\":1") != NULL);
    OB_ASSERT(strstr(buf, "\"held\":{\"kind\":\"material\",\"component\":\"capacitor\"}") != NULL);
    OB_ASSERT(strstr(buf, "\"pending_material\":{\"kind\":\"material\",\"component\":\"inductor\"},"
                          "\"progress\":0.500") != NULL);
    OB_ASSERT(strstr(buf, "\"id\":\"verifier_1\"") != NULL);
    OB_ASSERT(strstr(buf, "\"board_id\":8,\"state\":\"ready_to_test\"") != NULL);
    OB_ASSERT(strstr(buf, "\"progress\":0.250") != NULL);
    OB_ASSERT(strstr(buf, "\"orders\":[{\"id\":1,") != NULL);
}

static void test_serializer_reports_dash_stamina_and_round_status(void) {
    struct ob_game game;
    ob_game_init(&game, 2);

    game.round_id = 2;
    game.remaining_ms = 0;
    game.game_over = true;
    game.players[0].stamina_ms = 1250;
    game.players[0].dashing = true;
    game.players[0].exhausted = false;
    game.players[1].stamina_ms = 0;
    game.players[1].dashing = false;
    game.players[1].exhausted = true;

    char buf[OB_OBST_MAX_BYTES];
    size_t len = 0;
    OB_ASSERT(ob_serialize_obst(&game, 99U, buf, sizeof(buf), &len));

    OB_ASSERT(strstr(buf, "\"round_id\":2,\"players_count\":2,\"remaining_ms\":0") != NULL);
    OB_ASSERT(strstr(buf, "\"game_over\":true") != NULL);
    OB_ASSERT(strstr(buf, "\"stamina_ms\":1250,\"stamina_max_ms\":2000,"
                          "\"dashing\":true,\"exhausted\":false") != NULL);
    OB_ASSERT(strstr(buf, "\"stamina_ms\":0,\"stamina_max_ms\":2000,"
                          "\"dashing\":false,\"exhausted\":true") != NULL);
}

// ---------------------------------------------------------------------------
// Test Suite Entrypoint
// ---------------------------------------------------------------------------

void ob_run_serializer_tests(void) {
    OB_RUN_TEST(test_serializer_emits_self_describing_obst_with_tick_id);
    OB_RUN_TEST(test_serializer_fails_explicitly_on_small_buffer);
    OB_RUN_TEST(test_serializer_reports_production_progress_held_items_and_orders);
    OB_RUN_TEST(test_serializer_reports_dash_stamina_and_round_status);
}
