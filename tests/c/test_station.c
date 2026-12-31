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

static void place_player_next_to(struct ob_game *game, int player_idx, const char *station_id) {
    const struct ob_station *st = find_station(game, station_id);
    if (st == NULL) {
        return;
    }

    struct ob_player *p = &game->players[player_idx];
    float cx = st->bounds.x + st->bounds.w * 0.5f;
    float cy = st->bounds.y + st->bounds.h * 0.5f;

    if (st->bounds.x < 120.0f && st->bounds.y < 500.0f) {
        /* Left-side material bins: stand to the right. */
        p->x = st->bounds.x + st->bounds.w + 24.0f;
        p->y = cy;
    } else if (st->bounds.x > 1050.0f && st->bounds.y < 400.0f) {
        /* Right-side shipping dock: stand to the left. */
        p->x = st->bounds.x - 24.0f;
        p->y = cy;
    } else if (st->bounds.y < 200.0f) {
        /* Top-row stations: stand below. */
        p->x = cx;
        p->y = st->bounds.y + st->bounds.h + 24.0f;
    } else {
        /* Bottom-row stations: stand above. */
        p->x = cx;
        p->y = st->bounds.y - 24.0f;
    }
}

static void step_ticks(struct ob_game *game, int ticks) {
    for (int i = 0; i < ticks; ++i) {
        ob_game_step(game, OB_STEP_MS);
    }
}

// ---------------------------------------------------------------------------
// Material Bin, Intake, and Table Tests
// ---------------------------------------------------------------------------

static void test_material_bin_intake_and_table_staging(void) {
    struct ob_game game;
    ob_game_init(&game, 1);

    /* Pick up each material type from its corresponding bin and stage/retrieve on table_1. */
    const char *bins[OB_COMP_COUNT] = {"bin_resistor", "bin_capacitor", "bin_inductor"};
    const enum ob_component expected[OB_COMP_COUNT] = {
        OB_COMP_RESISTOR,
        OB_COMP_CAPACITOR,
        OB_COMP_INDUCTOR,
    };

    for (int c = 0; c < OB_COMP_COUNT; ++c) {
        place_player_next_to(&game, 0, bins[c]);
        ob_game_apply_action(&game, 0);
        OB_ASSERT_EQ_INT(OB_ITEM_MATERIAL, game.players[0].held.kind);
        OB_ASSERT_EQ_INT(expected[c], game.players[0].held.data.material);

        /* Cannot drop an item back onto a material bin. */
        ob_game_apply_action(&game, 0);
        OB_ASSERT_EQ_INT(OB_ITEM_MATERIAL, game.players[0].held.kind);

        /* Place onto empty table_1, verify occupied rejection, then retrieve and trash. */
        place_player_next_to(&game, 0, "table_1");
        ob_game_apply_action(&game, 0);
        OB_ASSERT_EQ_INT(OB_ITEM_NONE, game.players[0].held.kind);

        const struct ob_station *table = find_station(&game, "table_1");
        OB_ASSERT(table != NULL);
        OB_ASSERT_EQ_INT(OB_ITEM_MATERIAL, table->state.table.item.kind);
        OB_ASSERT_EQ_INT(expected[c], table->state.table.item.data.material);

        /* Retrieve back from table_1. */
        ob_game_apply_action(&game, 0);
        OB_ASSERT_EQ_INT(OB_ITEM_MATERIAL, game.players[0].held.kind);
        OB_ASSERT_EQ_INT(OB_ITEM_NONE, table->state.table.item.kind);

        place_player_next_to(&game, 0, "trash");
        ob_game_apply_action(&game, 0);
        OB_ASSERT_EQ_INT(OB_ITEM_NONE, game.players[0].held.kind);
    }
    OB_ASSERT_EQ_INT(3, game.recycled);

    /* Intake spawns raw boards with incrementing board_id; cannot drop onto intake or full table.
     */
    place_player_next_to(&game, 0, "intake");
    ob_game_apply_action(&game, 0);
    OB_ASSERT_EQ_INT(OB_ITEM_BOARD, game.players[0].held.kind);
    OB_ASSERT_EQ_INT(1, game.players[0].held.data.board.id);
    OB_ASSERT_EQ_INT(OB_BOARD_RAW, game.players[0].held.data.board.state);

    /* Dropping onto intake does nothing. */
    ob_game_apply_action(&game, 0);
    OB_ASSERT_EQ_INT(OB_ITEM_BOARD, game.players[0].held.kind);

    /* Place board 1 onto table_1, spawn board 2, verify table_1 rejects drop when occupied. */
    place_player_next_to(&game, 0, "table_1");
    ob_game_apply_action(&game, 0);
    OB_ASSERT_EQ_INT(OB_ITEM_NONE, game.players[0].held.kind);

    place_player_next_to(&game, 0, "intake");
    ob_game_apply_action(&game, 0);
    OB_ASSERT_EQ_INT(OB_ITEM_BOARD, game.players[0].held.kind);
    OB_ASSERT_EQ_INT(2, game.players[0].held.data.board.id);

    place_player_next_to(&game, 0, "table_1");
    ob_game_apply_action(&game, 0);
    OB_ASSERT_EQ_INT(OB_ITEM_BOARD, game.players[0].held.kind);
    OB_ASSERT_EQ_INT(2, game.players[0].held.data.board.id);
}

// ---------------------------------------------------------------------------
// Welder Timing & State Transition Tests
// ---------------------------------------------------------------------------

static void test_welder_solder_timing_pause_and_completion(void) {
    struct ob_game game;
    ob_game_init(&game, 2);

    const struct ob_station *welder = find_station(&game, "welder_1");
    OB_ASSERT(welder != NULL);

    /* Material cannot be dropped onto an empty welder. */
    place_player_next_to(&game, 0, "bin_resistor");
    ob_game_apply_action(&game, 0);
    place_player_next_to(&game, 0, "welder_1");
    ob_game_apply_action(&game, 0);
    OB_ASSERT_EQ_INT(OB_ITEM_MATERIAL, game.players[0].held.kind);
    OB_ASSERT(!welder->state.welder.has_pending_material);

    /* Player 2 spawns a raw board and places it on welder_1 -> transitions to soldering. */
    place_player_next_to(&game, 1, "intake");
    ob_game_apply_action(&game, 1);
    place_player_next_to(&game, 1, "welder_1");
    ob_game_apply_action(&game, 1);
    OB_ASSERT_EQ_INT(OB_ITEM_NONE, game.players[1].held.kind);
    OB_ASSERT(welder->state.welder.has_board);
    OB_ASSERT_EQ_INT(OB_BOARD_SOLDERING, welder->state.welder.board.state);
    OB_ASSERT(!ob_station_welder_is_active(welder));
    OB_ASSERT_NEAR(0.0f, ob_station_welder_progress(welder), 0.001f);

    /* Player 1 drops pending resistor onto welder_1 -> welder becomes active with 2000 ms timer. */
    ob_game_apply_action(&game, 0);
    OB_ASSERT_EQ_INT(OB_ITEM_NONE, game.players[0].held.kind);
    OB_ASSERT(ob_station_welder_is_active(welder));
    OB_ASSERT_EQ_INT(OB_SOLDER_MS, welder->state.welder.remaining_ms);
    OB_ASSERT_NEAR(0.0f, ob_station_welder_progress(welder), 0.001f);

    /* Cannot retrieve board while material is pending. */
    ob_game_apply_action(&game, 0);
    OB_ASSERT_EQ_INT(OB_ITEM_NONE, game.players[0].held.kind);
    OB_ASSERT(welder->state.welder.has_board);

    /* Without SOLDER held, welder makes zero progress. */
    step_ticks(&game, 10);
    OB_ASSERT_EQ_INT(OB_SOLDER_MS, welder->state.welder.remaining_ms);

    /* Both players holding SOLDER next to welder_1 still advances at 1x speed (1000 ms in 20
     * ticks). */
    game.players[0].input_mask = OB_BTN_SOLDER;
    game.players[1].input_mask = OB_BTN_SOLDER;
    step_ticks(&game, 20);
    OB_ASSERT_EQ_INT(1000, welder->state.welder.remaining_ms);
    OB_ASSERT_NEAR(0.5f, ob_station_welder_progress(welder), 0.001f);

    /* Releasing SOLDER pauses progress without resetting. */
    game.players[0].input_mask = 0;
    game.players[1].input_mask = 0;
    step_ticks(&game, 10);
    OB_ASSERT_EQ_INT(1000, welder->state.welder.remaining_ms);

    /* Holding SOLDER for 19 more ticks (950 ms) is still not done; 20th tick completes solder. */
    game.players[0].input_mask = OB_BTN_SOLDER;
    step_ticks(&game, 19);
    OB_ASSERT_EQ_INT(50, welder->state.welder.remaining_ms);
    OB_ASSERT(welder->state.welder.has_pending_material);

    step_ticks(&game, 1);
    OB_ASSERT(!welder->state.welder.has_pending_material);
    OB_ASSERT(!ob_station_welder_is_active(welder));
    OB_ASSERT_EQ_INT(OB_BOARD_READY_TO_TEST, welder->state.welder.board.state);
    OB_ASSERT_EQ_INT(1, welder->state.welder.board.counts[OB_COMP_RESISTOR]);
    OB_ASSERT_NEAR(0.0f, ob_station_welder_progress(welder), 0.001f);

    /* Dropping a second material directly onto the welder transitions the board back to soldering.
     */
    game.players[0].input_mask = 0;
    place_player_next_to(&game, 1, "bin_capacitor");
    ob_game_apply_action(&game, 1);
    place_player_next_to(&game, 1, "welder_1");
    ob_game_apply_action(&game, 1);
    OB_ASSERT(ob_station_welder_is_active(welder));
    OB_ASSERT_EQ_INT(OB_BOARD_SOLDERING, welder->state.welder.board.state);

    game.players[1].input_mask = OB_BTN_SOLDER;
    step_ticks(&game, 40);
    game.players[1].input_mask = 0;
    OB_ASSERT(!ob_station_welder_is_active(welder));
    OB_ASSERT_EQ_INT(OB_BOARD_READY_TO_TEST, welder->state.welder.board.state);
    OB_ASSERT_EQ_INT(1, welder->state.welder.board.counts[OB_COMP_CAPACITOR]);

    /* Player 1 retrieves the ready_to_test board once no material is pending. */
    ob_game_apply_action(&game, 0);
    OB_ASSERT(!welder->state.welder.has_board);
    OB_ASSERT_EQ_INT(OB_ITEM_BOARD, game.players[0].held.kind);
    OB_ASSERT_EQ_INT(OB_BOARD_READY_TO_TEST, game.players[0].held.data.board.state);
    OB_ASSERT_EQ_INT(1, game.players[0].held.data.board.counts[OB_COMP_RESISTOR]);
    OB_ASSERT_EQ_INT(1, game.players[0].held.data.board.counts[OB_COMP_CAPACITOR]);

    /* A ready_to_test board can re-enter a welder to solder another component. */
    ob_game_apply_action(&game, 0);
    OB_ASSERT(welder->state.welder.has_board);
    OB_ASSERT_EQ_INT(OB_BOARD_SOLDERING, welder->state.welder.board.state);
}

// ---------------------------------------------------------------------------
// Verifier, Shipping, and Trash Protection Tests
// ---------------------------------------------------------------------------

static void test_verifier_passes_locks_order_protects_trash_and_ships(void) {
    struct ob_game game;
    ob_game_init(&game, 1);

    /* Set a known 2-component order in slot 0: 1 resistor + 1 capacitor (score = 20). */
    game.orders[0] = (struct ob_order){.id = 1, .req = {1, 1, 0}, .locked_board_id = 0};
    game.orders[1] = (struct ob_order){.id = 2, .req = {0, 0, 2}, .locked_board_id = 0};
    game.orders[2] = (struct ob_order){.id = 3, .req = {2, 0, 1}, .locked_board_id = 0};
    game.next_order_id = 4;

    /* Prepare a ready_to_test board matching order 1. */
    struct ob_board board = ob_board_make_raw(5);
    board.counts[OB_COMP_RESISTOR] = 1;
    board.counts[OB_COMP_CAPACITOR] = 1;
    board.state = OB_BOARD_READY_TO_TEST;
    game.players[0].held = ob_item_board(&board);

    /* Shipping rejects unverified ready_to_test board. */
    place_player_next_to(&game, 0, "shipping");
    ob_game_apply_action(&game, 0);
    OB_ASSERT_EQ_INT(OB_ITEM_BOARD, game.players[0].held.kind);
    OB_ASSERT_EQ_INT(0, game.score);

    /* Place board onto verifier_1 and walk away to prove inspection is automatic. */
    place_player_next_to(&game, 0, "verifier_1");
    ob_game_apply_action(&game, 0);
    OB_ASSERT_EQ_INT(OB_ITEM_NONE, game.players[0].held.kind);

    const struct ob_station *verifier = find_station(&game, "verifier_1");
    OB_ASSERT(verifier != NULL);
    OB_ASSERT(ob_station_verifier_is_active(verifier));
    OB_ASSERT_EQ_INT(OB_INSPECTION_MS, verifier->state.verifier.remaining_ms);

    /* Cannot retrieve board while inspection is still in progress. */
    ob_game_apply_action(&game, 0);
    OB_ASSERT_EQ_INT(OB_ITEM_NONE, game.players[0].held.kind);

    /* Move player to center of floor; advance 40 ticks (2000 ms) -> progress 0.500. */
    game.players[0].x = 560.0f;
    game.players[0].y = 370.0f;
    step_ticks(&game, 40);
    OB_ASSERT_EQ_INT(2000, verifier->state.verifier.remaining_ms);
    OB_ASSERT_NEAR(0.5f, ob_station_verifier_progress(verifier), 0.001f);

    /* Advance final 40 ticks (4000 ms total) -> passed and bidirectionally locked to order 1. */
    step_ticks(&game, 40);
    OB_ASSERT(!ob_station_verifier_is_active(verifier));
    OB_ASSERT_NEAR(0.0f, ob_station_verifier_progress(verifier), 0.001f);
    OB_ASSERT_EQ_INT(OB_BOARD_PASSED, verifier->state.verifier.board.state);
    OB_ASSERT_EQ_INT(1, verifier->state.verifier.board.locked_order_id);
    OB_ASSERT_EQ_INT(5, game.orders[0].locked_board_id);

    /* Retrieve passed board from verifier_1. */
    place_player_next_to(&game, 0, "verifier_1");
    ob_game_apply_action(&game, 0);
    OB_ASSERT(!verifier->state.verifier.has_board);
    OB_ASSERT_EQ_INT(OB_ITEM_BOARD, game.players[0].held.kind);
    OB_ASSERT_EQ_INT(OB_BOARD_PASSED, game.players[0].held.data.board.state);

    /* Finalized passed board cannot re-enter a welder or verifier. */
    place_player_next_to(&game, 0, "welder_1");
    ob_game_apply_action(&game, 0);
    OB_ASSERT_EQ_INT(OB_ITEM_BOARD, game.players[0].held.kind);
    place_player_next_to(&game, 0, "verifier_1");
    ob_game_apply_action(&game, 0);
    OB_ASSERT_EQ_INT(OB_ITEM_BOARD, game.players[0].held.kind);

    /* Trash MUST block disposal of an order-locked board. */
    place_player_next_to(&game, 0, "trash");
    ob_game_apply_action(&game, 0);
    OB_ASSERT_EQ_INT(OB_ITEM_BOARD, game.players[0].held.kind);
    OB_ASSERT_EQ_INT(0, game.recycled);
    OB_ASSERT_EQ_INT(5, game.orders[0].locked_board_id);

    /* Ship at shipping dock: awards 10 + 5*2 = 20, increments completed, replaces order 1. */
    place_player_next_to(&game, 0, "shipping");
    ob_game_apply_action(&game, 0);
    OB_ASSERT_EQ_INT(OB_ITEM_NONE, game.players[0].held.kind);
    OB_ASSERT_EQ_INT(20, game.score);
    OB_ASSERT_EQ_INT(1, game.completed);
    OB_ASSERT_EQ_INT(4, game.orders[0].id);
    OB_ASSERT_EQ_INT(0, game.orders[0].locked_board_id);
}

static void test_verifier_marks_unmatched_board_failed_and_trash_recycles_it(void) {
    struct ob_game game;
    ob_game_init(&game, 1);

    /* A raw board with [0, 0, 0] can never match any valid 1..4 component order. */
    place_player_next_to(&game, 0, "intake");
    ob_game_apply_action(&game, 0);
    place_player_next_to(&game, 0, "verifier_2");
    ob_game_apply_action(&game, 0);
    OB_ASSERT_EQ_INT(OB_ITEM_NONE, game.players[0].held.kind);

    step_ticks(&game, 80);

    const struct ob_station *verifier = find_station(&game, "verifier_2");
    OB_ASSERT(verifier != NULL);
    OB_ASSERT(verifier->state.verifier.has_board);
    OB_ASSERT_EQ_INT(OB_BOARD_FAILED, verifier->state.verifier.board.state);
    OB_ASSERT_EQ_INT(0, verifier->state.verifier.board.locked_order_id);

    /* Retrieve failed board; shipping rejects it, welder rejects it, trash recycles it. */
    ob_game_apply_action(&game, 0);
    OB_ASSERT_EQ_INT(OB_ITEM_BOARD, game.players[0].held.kind);

    place_player_next_to(&game, 0, "shipping");
    ob_game_apply_action(&game, 0);
    OB_ASSERT_EQ_INT(OB_ITEM_BOARD, game.players[0].held.kind);
    OB_ASSERT_EQ_INT(0, game.completed);

    place_player_next_to(&game, 0, "welder_1");
    ob_game_apply_action(&game, 0);
    OB_ASSERT_EQ_INT(OB_ITEM_BOARD, game.players[0].held.kind);

    place_player_next_to(&game, 0, "trash");
    ob_game_apply_action(&game, 0);
    OB_ASSERT_EQ_INT(OB_ITEM_NONE, game.players[0].held.kind);
    OB_ASSERT_EQ_INT(1, game.recycled);
}

// ---------------------------------------------------------------------------
// Test Suite Entrypoint
// ---------------------------------------------------------------------------

void ob_run_station_tests(void) {
    OB_RUN_TEST(test_material_bin_intake_and_table_staging);
    OB_RUN_TEST(test_welder_solder_timing_pause_and_completion);
    OB_RUN_TEST(test_verifier_passes_locks_order_protects_trash_and_ships);
    OB_RUN_TEST(test_verifier_marks_unmatched_board_failed_and_trash_recycles_it);
}
