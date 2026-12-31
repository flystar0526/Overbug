#ifndef OVERBUG_SERVER_ORDER_H
#define OVERBUG_SERVER_ORDER_H

#include <stdbool.h>

#include "overbug/types.h"

// ---------------------------------------------------------------------------
// Order lifecycle and deterministic RNG
// ---------------------------------------------------------------------------

/* Seeds game->rng_state from game->round_id and populates OB_ORDER_COUNT open orders. */
void ob_order_init_round(struct ob_game *game);

/* Generates the next deterministic order with 0..2 of each component and 1..4 total. */
struct ob_order ob_order_generate(struct ob_game *game);

// ---------------------------------------------------------------------------
// Order matching, locking, and shipping
// ---------------------------------------------------------------------------

/* Returns points awarded for shipping order: 10 + 5 * total_components. */
int ob_order_score(const struct ob_order *order);

/*
 * Finds the first unlocked open order matching board->counts and bidirectionally locks both.
 * Returns true if an order was matched and locked; leaves both unchanged otherwise.
 */
bool ob_order_try_lock(struct ob_game *game, struct ob_board *board);

/*
 * Ships a passed, bidirectionally order-locked board: adds its score, increments completed,
 * and replaces the fulfilled order with a newly generated one.
 * Returns true if shipped; leaves game state unchanged otherwise.
 */
bool ob_order_try_ship(struct ob_game *game, const struct ob_board *board);

#endif /* OVERBUG_SERVER_ORDER_H */
