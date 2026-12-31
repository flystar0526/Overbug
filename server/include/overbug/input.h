#ifndef OVERBUG_SERVER_INPUT_H
#define OVERBUG_SERVER_INPUT_H

#include <stdbool.h>
#include <stdint.h>

#include "overbug/types.h"

// ---------------------------------------------------------------------------
// Types
// ---------------------------------------------------------------------------

struct ob_input_state {
    uint8_t mask[OB_MAX_PLAYERS];
    bool fresh[OB_MAX_PLAYERS];
};

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

void ob_input_init(struct ob_input_state *in);
void ob_input_apply_packet(struct ob_input_state *in, int players_count, uint8_t player_id,
                           uint8_t button_mask);
void ob_input_sync_to_game(struct ob_input_state *in, struct ob_game *game);

#endif /* OVERBUG_SERVER_INPUT_H */
