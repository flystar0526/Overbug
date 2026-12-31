#include "overbug/order.h"

#include <stdint.h>
#include <string.h>

// ---------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------

#define OB_ORDER_MIN_COMPONENTS 1
#define OB_ORDER_MAX_COMPONENTS 4
#define OB_ORDER_COMP_CHOICES 3U
#define OB_ORDER_BASE_SCORE 10
#define OB_ORDER_COMPONENT_SCORE 5

#define OB_RNG_SEED_MIX 0x9E3779B97F4A7C15ULL
#define OB_RNG_LCG_MUL 6364136223846793005ULL
#define OB_RNG_LCG_INC 1442695040888963407ULL

// ---------------------------------------------------------------------------
// Internal helpers
// ---------------------------------------------------------------------------

static uint32_t next_random_u32(uint64_t *state) {
    *state = (*state) * OB_RNG_LCG_MUL + OB_RNG_LCG_INC;
    return (uint32_t)(*state >> 32);
}

static bool board_matches_order(const struct ob_order *order, const struct ob_board *board) {
    for (int c = 0; c < OB_COMP_COUNT; ++c) {
        if (order->req[c] != board->counts[c]) {
            return false;
        }
    }
    return true;
}

static int find_order_index_by_id(const struct ob_game *game, int order_id) {
    for (int i = 0; i < game->order_count; ++i) {
        if (game->orders[i].id == order_id) {
            return i;
        }
    }
    return -1;
}

// ---------------------------------------------------------------------------
// Order lifecycle and deterministic RNG
// ---------------------------------------------------------------------------

void ob_order_init_round(struct ob_game *game) {
    game->rng_state = OB_RNG_SEED_MIX ^ (uint64_t)(game->round_id + 6);
    (void)next_random_u32(&game->rng_state);

    game->order_count = OB_ORDER_COUNT;
    for (int i = 0; i < OB_ORDER_COUNT; ++i) {
        game->orders[i] = ob_order_generate(game);
    }
}

struct ob_order ob_order_generate(struct ob_game *game) {
    struct ob_order order;
    memset(&order, 0, sizeof(order));
    order.id = game->next_order_id++;

    int total = 0;
    do {
        total = 0;
        for (int c = 0; c < OB_COMP_COUNT; ++c) {
            order.req[c] = (int)(next_random_u32(&game->rng_state) % OB_ORDER_COMP_CHOICES);
            total += order.req[c];
        }
    } while (total < OB_ORDER_MIN_COMPONENTS || total > OB_ORDER_MAX_COMPONENTS);

    return order;
}

// ---------------------------------------------------------------------------
// Order matching, locking, and shipping
// ---------------------------------------------------------------------------

int ob_order_score(const struct ob_order *order) {
    int total = 0;
    for (int c = 0; c < OB_COMP_COUNT; ++c) {
        total += order->req[c];
    }
    return OB_ORDER_BASE_SCORE + total * OB_ORDER_COMPONENT_SCORE;
}

bool ob_order_try_lock(struct ob_game *game, struct ob_board *board) {
    for (int i = 0; i < game->order_count; ++i) {
        struct ob_order *order = &game->orders[i];
        if (order->locked_board_id != 0) {
            continue;
        }
        if (!board_matches_order(order, board)) {
            continue;
        }

        board->locked_order_id = order->id;
        order->locked_board_id = board->id;
        return true;
    }
    return false;
}

bool ob_order_try_ship(struct ob_game *game, const struct ob_board *board) {
    if (board->state != OB_BOARD_PASSED || board->locked_order_id == 0) {
        return false;
    }

    int index = find_order_index_by_id(game, board->locked_order_id);
    if (index < 0) {
        return false;
    }
    if (game->orders[index].locked_board_id != board->id) {
        return false;
    }

    game->score += ob_order_score(&game->orders[index]);
    game->completed += 1;
    game->orders[index] = ob_order_generate(game);
    return true;
}
