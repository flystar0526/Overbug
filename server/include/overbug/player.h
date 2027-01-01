#ifndef OVERBUG_SERVER_PLAYER_H
#define OVERBUG_SERVER_PLAYER_H

#include <stdint.h>

#include "overbug/types.h"

// ---------------------------------------------------------------------------
// Movement helpers
// ---------------------------------------------------------------------------

void ob_player_compute_direction(uint8_t mask, float *dx, float *dy);
void ob_player_move_step(const struct ob_game *game, struct ob_player *player, float dt,
                         float speed);

// ---------------------------------------------------------------------------
// Simulation update
// ---------------------------------------------------------------------------

/* Updates Dash/Stamina state and integrates sub-stepped player movement for step_ms. */
void ob_player_update(struct ob_game *game, struct ob_player *player, int step_ms);

#endif /* OVERBUG_SERVER_PLAYER_H */
