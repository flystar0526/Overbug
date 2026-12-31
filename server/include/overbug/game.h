#ifndef OVERBUG_SERVER_GAME_H
#define OVERBUG_SERVER_GAME_H

#include <stdbool.h>

#include "overbug/types.h"

void ob_game_init(struct ob_game *game, int players_count);
void ob_game_step(struct ob_game *game, int step_ms);

#endif /* OVERBUG_SERVER_GAME_H */
