#ifndef OVERBUG_SERVER_STATION_H
#define OVERBUG_SERVER_STATION_H

#include <stdbool.h>

#include "overbug/types.h"

// ---------------------------------------------------------------------------
// Station interaction & simulation
// ---------------------------------------------------------------------------

/* Executes one ACTION press against the nearest station within OB_INTERACT_DISTANCE. */
void ob_station_interact(struct ob_game *game, struct ob_player *player);

/* Advances active welders (when an adjacent player holds SOLDER) and verifiers. */
void ob_station_update_all(struct ob_game *game, int step_ms);

// ---------------------------------------------------------------------------
// Station state queries
// ---------------------------------------------------------------------------

bool ob_station_welder_is_active(const struct ob_station *station);
bool ob_station_verifier_is_active(const struct ob_station *station);

/* Returns true if player is holding SOLDER with an active welder as their nearest station. */
bool ob_station_player_is_soldering(struct ob_game *game, const struct ob_player *player);

/* Returns normalized [0.0, 1.0] progress while active, or 0.0 otherwise. */
float ob_station_welder_progress(const struct ob_station *station);
float ob_station_verifier_progress(const struct ob_station *station);

#endif /* OVERBUG_SERVER_STATION_H */
