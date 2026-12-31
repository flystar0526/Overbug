#ifndef OVERBUG_SERVER_INPUT_H
#define OVERBUG_SERVER_INPUT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "overbug/types.h"

// ---------------------------------------------------------------------------
// Types
// ---------------------------------------------------------------------------

struct ob_input_state {
    uint8_t mask[OB_MAX_PLAYERS];
    bool fresh[OB_MAX_PLAYERS];
    int action_queue[OB_MAX_PLAYERS];
    size_t action_count;
};

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

void ob_input_init(struct ob_input_state *in);

/* Updates held button mask and enqueues one rising-edge ACTION per player in arrival order. */
void ob_input_apply_packet(struct ob_input_state *in, int players_count, uint8_t player_id,
                           uint8_t button_mask);

/* Copies updated held button masks into game->players[].input_mask. */
void ob_input_sync_to_game(struct ob_input_state *in, struct ob_game *game);

/*
 * Copies queued rising-edge ACTION player indices in arrival order into out_players
 * and clears the queue for the next tick. Returns the number of entries written.
 */
size_t ob_input_pop_tick_actions(struct ob_input_state *in, int *out_players, size_t max_players);

#endif /* OVERBUG_SERVER_INPUT_H */
