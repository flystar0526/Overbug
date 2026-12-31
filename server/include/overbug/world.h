#ifndef OVERBUG_SERVER_WORLD_H
#define OVERBUG_SERVER_WORLD_H

#include <stdbool.h>

#include "overbug/types.h"

struct ob_rect ob_world_floor(void);
void ob_world_init_stations(struct ob_game *game);

float ob_world_clampf(float value, float low, float high);
float ob_world_distance_to_rect(float px, float py, const struct ob_rect *rect);
bool ob_world_hits_any_station(const struct ob_game *game, float px, float py, float radius);
struct ob_station *ob_world_nearest_station(struct ob_game *game, float px, float py,
                                            float max_distance);

#endif /* OVERBUG_SERVER_WORLD_H */
