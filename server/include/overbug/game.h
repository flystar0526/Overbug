#ifndef OVERBUG_SERVER_GAME_H
#define OVERBUG_SERVER_GAME_H

#include <stdbool.h>

#include "overbug/types.h"

void ob_game_init(struct ob_game *game, int players_count);

/* Dispatches one rising-edge ACTION press for player_index (0-based) while the Round is active. */
void ob_game_apply_action(struct ob_game *game, int player_index);

/*
 * Advances the simulation by step_ms milliseconds, or handles edge-triggered
 * Round Restart when game_over is set.
 * Returns true if a new Round was started on this step.
 */
bool ob_game_step(struct ob_game *game, int step_ms);

#endif /* OVERBUG_SERVER_GAME_H */
