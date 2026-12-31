#include "overbug/player.h"

#include <math.h>

#include "overbug/world.h"

// ---------------------------------------------------------------------------
// Movement helpers
// ---------------------------------------------------------------------------

void ob_player_compute_direction(uint8_t mask, float *dx, float *dy) {
    float x = 0.0f;
    float y = 0.0f;

    if ((mask & OB_BTN_LEFT) != 0U) {
        x -= 1.0f;
    }
    if ((mask & OB_BTN_RIGHT) != 0U) {
        x += 1.0f;
    }
    if ((mask & OB_BTN_UP) != 0U) {
        y -= 1.0f;
    }
    if ((mask & OB_BTN_DOWN) != 0U) {
        y += 1.0f;
    }

    *dx = x;
    *dy = y;
}

void ob_player_move_step(const struct ob_game *game, struct ob_player *player, float dt,
                         float speed) {
    float dx = 0.0f;
    float dy = 0.0f;
    ob_player_compute_direction(player->input_mask, &dx, &dy);

    float length = sqrtf(dx * dx + dy * dy);
    if (length <= 0.0f) {
        return;
    }
    dx /= length;
    dy /= length;

    float next_x = ob_world_clampf(player->x + dx * speed * dt, OB_FLOOR_X + OB_PLAYER_RADIUS,
                                   OB_FLOOR_X + OB_FLOOR_W - OB_PLAYER_RADIUS);
    float next_y = ob_world_clampf(player->y + dy * speed * dt, OB_FLOOR_Y + OB_PLAYER_RADIUS,
                                   OB_FLOOR_Y + OB_FLOOR_H - OB_PLAYER_RADIUS);

    if (ob_world_hits_any_station(game, next_x, next_y, OB_PLAYER_RADIUS)) {
        return;
    }
    player->x = next_x;
    player->y = next_y;
}

// ---------------------------------------------------------------------------
// Simulation update
// ---------------------------------------------------------------------------

void ob_player_update(struct ob_game *game, struct ob_player *player, int step_ms) {
    float dt = (float)step_ms / 1000.0f;

    while (dt > 0.0f) {
        float step = dt < OB_MOVE_STEP_SECONDS ? dt : OB_MOVE_STEP_SECONDS;
        ob_player_move_step(game, player, step, OB_PLAYER_SPEED);
        dt -= step;
    }
}
