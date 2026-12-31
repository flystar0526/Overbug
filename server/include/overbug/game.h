#ifndef OVERBUG_SERVER_GAME_H
#define OVERBUG_SERVER_GAME_H

#include "overbug/types.h"

void ob_game_init(struct ob_game *game, int players_count);

/* Dispatches one rising-edge ACTION press for player_index (0-based) if in range. */
void ob_game_apply_action(struct ob_game *game, int player_index);

/* Advances player movement and timed stations by step_ms milliseconds. */
void ob_game_step(struct ob_game *game, int step_ms);

#endif /* OVERBUG_SERVER_GAME_H */
