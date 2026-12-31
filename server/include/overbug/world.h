#ifndef OVERBUG_SERVER_WORLD_H
#define OVERBUG_SERVER_WORLD_H

#include <stdbool.h>

#include "overbug/types.h"

// ---------------------------------------------------------------------------
// World layout and initialization
// ---------------------------------------------------------------------------

struct ob_rect ob_world_floor(void);
void ob_world_init_stations(struct ob_game *game);

// ---------------------------------------------------------------------------
// Geometry and collision helpers
// ---------------------------------------------------------------------------

/* Clamps value to the inclusive range [low, high]. */
float ob_world_clampf(float value, float low, float high);

/* Returns the Euclidean distance from (px, py) to the nearest point on rect (0 if inside). */
float ob_world_distance_to_rect(float px, float py, const struct ob_rect *rect);

/* Returns true if a circle at (px, py) with the given radius overlaps any station in game. */
bool ob_world_hits_any_station(const struct ob_game *game, float px, float py, float radius);

/*
 * Returns the nearest station strictly closer than max_distance to (px, py), or NULL if none
 * qualify. Ties preserve station layout order.
 */
struct ob_station *ob_world_nearest_station(struct ob_game *game, float px, float py,
                                            float max_distance);

#endif /* OVERBUG_SERVER_WORLD_H */
