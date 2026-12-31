#include "overbug/game.h"
#include "overbug/order.h"
#include "test_runner.h"

// ---------------------------------------------------------------------------
// Deterministic Order Generation Tests
// ---------------------------------------------------------------------------

static void test_orders_generate_valid_deterministic_sequences_per_game(void) {
    struct ob_game game_a;
    struct ob_game game_b;
    ob_game_init(&game_a, 2);
    ob_game_init(&game_b, 2);

    OB_ASSERT_EQ_INT(OB_ORDER_COUNT, game_a.order_count);
    OB_ASSERT_EQ_INT(OB_ORDER_COUNT, game_b.order_count);

    /* Advance game_a extra times first to prove game_b RNG is completely isolated. */
    for (int i = 0; i < 20; ++i) {
        struct ob_order extra = ob_order_generate(&game_a);
        int total = extra.req[0] + extra.req[1] + extra.req[2];
        OB_ASSERT(extra.req[0] >= 0 && extra.req[0] <= 2);
        OB_ASSERT(extra.req[1] >= 0 && extra.req[1] <= 2);
        OB_ASSERT(extra.req[2] >= 0 && extra.req[2] <= 2);
        OB_ASSERT(total >= 1 && total <= 4);
        OB_ASSERT_EQ_INT(0, extra.locked_board_id);
    }

    struct ob_game game_c;
    ob_game_init(&game_c, 2);

    for (int i = 0; i < OB_ORDER_COUNT; ++i) {
        OB_ASSERT_EQ_INT(i + 1, game_b.orders[i].id);
        OB_ASSERT_EQ_INT(game_b.orders[i].id, game_c.orders[i].id);
        OB_ASSERT_EQ_INT(0, game_b.orders[i].locked_board_id);
        int total = 0;
        for (int c = 0; c < OB_COMP_COUNT; ++c) {
            OB_ASSERT_EQ_INT(game_b.orders[i].req[c], game_c.orders[i].req[c]);
            OB_ASSERT(game_b.orders[i].req[c] >= 0 && game_b.orders[i].req[c] <= 2);
            total += game_b.orders[i].req[c];
        }
        OB_ASSERT(total >= 1 && total <= 4);
    }

    /* Subsequent generated orders also match identically across independent games. */
    for (int step = 0; step < 10; ++step) {
        struct ob_order ob = ob_order_generate(&game_b);
        struct ob_order oc = ob_order_generate(&game_c);
        OB_ASSERT_EQ_INT(ob.id, oc.id);
        OB_ASSERT_EQ_INT(ob.req[0], oc.req[0]);
        OB_ASSERT_EQ_INT(ob.req[1], oc.req[1]);
        OB_ASSERT_EQ_INT(ob.req[2], oc.req[2]);
    }
}

// ---------------------------------------------------------------------------
// Order Matching & Locking Tests
// ---------------------------------------------------------------------------

static void test_order_try_lock_matches_unlocked_and_skips_locked_orders(void) {
    struct ob_game game;
    ob_game_init(&game, 1);

    /* Configure two identical orders and one distinct order. */
    game.orders[0] = (struct ob_order){.id = 10, .req = {1, 0, 1}, .locked_board_id = 0};
    game.orders[1] = (struct ob_order){.id = 11, .req = {1, 0, 1}, .locked_board_id = 0};
    game.orders[2] = (struct ob_order){.id = 12, .req = {0, 2, 0}, .locked_board_id = 0};

    struct ob_board board_a = ob_board_make_raw(101);
    board_a.counts[OB_COMP_RESISTOR] = 1;
    board_a.counts[OB_COMP_INDUCTOR] = 1;

    OB_ASSERT(ob_order_try_lock(&game, &board_a));
    OB_ASSERT_EQ_INT(10, board_a.locked_order_id);
    OB_ASSERT_EQ_INT(101, game.orders[0].locked_board_id);
    OB_ASSERT_EQ_INT(0, game.orders[1].locked_board_id);

    /* Second identical board must skip order 10 and lock order 11. */
    struct ob_board board_b = ob_board_make_raw(102);
    board_b.counts[OB_COMP_RESISTOR] = 1;
    board_b.counts[OB_COMP_INDUCTOR] = 1;

    OB_ASSERT(ob_order_try_lock(&game, &board_b));
    OB_ASSERT_EQ_INT(11, board_b.locked_order_id);
    OB_ASSERT_EQ_INT(102, game.orders[1].locked_board_id);

    /* Third identical board has no unlocked matching order left. */
    struct ob_board board_c = ob_board_make_raw(103);
    board_c.counts[OB_COMP_RESISTOR] = 1;
    board_c.counts[OB_COMP_INDUCTOR] = 1;

    OB_ASSERT(!ob_order_try_lock(&game, &board_c));
    OB_ASSERT_EQ_INT(0, board_c.locked_order_id);
}

// ---------------------------------------------------------------------------
// Shipping & Scoring Tests
// ---------------------------------------------------------------------------

static void test_order_try_ship_scores_and_replaces_only_fulfilled_order(void) {
    struct ob_game game;
    ob_game_init(&game, 1);

    game.orders[0] = (struct ob_order){.id = 1, .req = {2, 1, 0}, .locked_board_id = 0};
    game.orders[1] = (struct ob_order){.id = 2, .req = {0, 0, 1}, .locked_board_id = 0};
    game.orders[2] = (struct ob_order){.id = 3, .req = {1, 1, 1}, .locked_board_id = 0};
    game.next_order_id = 4;

    struct ob_board board = ob_board_make_raw(7);
    board.counts[OB_COMP_RESISTOR] = 2;
    board.counts[OB_COMP_CAPACITOR] = 1;

    /* Unlocked or non-passed board cannot ship. */
    OB_ASSERT(!ob_order_try_ship(&game, &board));

    OB_ASSERT(ob_order_try_lock(&game, &board));
    board.state = OB_BOARD_READY_TO_TEST;
    OB_ASSERT(!ob_order_try_ship(&game, &board));
    OB_ASSERT_EQ_INT(0, game.score);
    OB_ASSERT_EQ_INT(0, game.completed);

    /* Mismatched lock IDs cannot ship. */
    struct ob_board spoofed = board;
    spoofed.id = 999;
    spoofed.state = OB_BOARD_PASSED;
    OB_ASSERT(!ob_order_try_ship(&game, &spoofed));

    /* Valid passed + bidirectionally locked board ships for 10 + 5 * 3 = 25 points. */
    board.state = OB_BOARD_PASSED;
    OB_ASSERT_EQ_INT(25, ob_order_score(&game.orders[0]));
    OB_ASSERT(ob_order_try_ship(&game, &board));
    OB_ASSERT_EQ_INT(25, game.score);
    OB_ASSERT_EQ_INT(1, game.completed);

    /* Slot 0 received replacement order #4; slots 1 and 2 are untouched. */
    OB_ASSERT_EQ_INT(4, game.orders[0].id);
    OB_ASSERT_EQ_INT(0, game.orders[0].locked_board_id);
    int total = game.orders[0].req[0] + game.orders[0].req[1] + game.orders[0].req[2];
    OB_ASSERT(total >= 1 && total <= 4);
    OB_ASSERT_EQ_INT(2, game.orders[1].id);
    OB_ASSERT_EQ_INT(3, game.orders[2].id);
}

// ---------------------------------------------------------------------------
// Test Suite Entrypoint
// ---------------------------------------------------------------------------

void ob_run_order_tests(void) {
    OB_RUN_TEST(test_orders_generate_valid_deterministic_sequences_per_game);
    OB_RUN_TEST(test_order_try_lock_matches_unlocked_and_skips_locked_orders);
    OB_RUN_TEST(test_order_try_ship_scores_and_replaces_only_fulfilled_order);
}
