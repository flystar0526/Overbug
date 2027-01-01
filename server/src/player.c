#include "overbug/player.h"

#include <math.h>

#include "overbug/station.h"
#include "overbug/world.h"

// ---------------------------------------------------------------------------
// Dash & Stamina helpers
// ---------------------------------------------------------------------------

static bool update_player_dash(struct ob_game *game, struct ob_player *player, int step_ms) {
    float dx = 0.0f;
    float dy = 0.0f;
    ob_player_compute_direction(player->input_mask, &dx, &dy);

    bool moving = (dx != 0.0f || dy != 0.0f);
    bool want_dash = moving && ((player->input_mask & OB_BTN_SOLDER) != 0U) &&
                     !ob_station_player_is_soldering(game, player);

    if (want_dash && !player->exhausted && player->stamina_ms > 0) {
        player->stamina_ms -= step_ms;
        if (player->stamina_ms <= 0) {
            player->stamina_ms = 0;
            player->exhausted = true;
            player->dashing = false;
        } else {
            player->dashing = true;
        }
        return true;
    }

    player->dashing = false;
    player->stamina_ms += step_ms / 2;
    if (player->stamina_ms > OB_STAMINA_MAX_MS) {
        player->stamina_ms = OB_STAMINA_MAX_MS;
    }
    if (player->exhausted && player->stamina_ms >= OB_STAMINA_RECOVER_MS) {
        player->exhausted = false;
    }
    return false;
}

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
    if (step_ms <= 0) {
        return;
    }

    bool dashed = update_player_dash(game, player, step_ms);
    float speed = dashed ? OB_PLAYER_SPEED * OB_DASH_SPEED_MULT : OB_PLAYER_SPEED;
    float dt = (float)step_ms / 1000.0f;

    while (dt > 0.0f) {
        float step = dt < OB_MOVE_STEP_SECONDS ? dt : OB_MOVE_STEP_SECONDS;
        ob_player_move_step(game, player, step, speed);
        dt -= step;
    }
}
