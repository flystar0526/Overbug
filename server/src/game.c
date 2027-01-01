#include "overbug/game.h"

#include <string.h>

#include "overbug/order.h"
#include "overbug/player.h"
#include "overbug/station.h"
#include "overbug/world.h"

// ---------------------------------------------------------------------------
// Spawn configuration
// ---------------------------------------------------------------------------

static const float k_spawn_x[OB_MAX_PLAYERS] = {560.0f, 620.0f, 500.0f, 680.0f};
static const float k_spawn_y = 370.0f;

// ---------------------------------------------------------------------------
// Round lifecycle helpers
// ---------------------------------------------------------------------------

static void init_round(struct ob_game *game, int players_count, int round_id) {
    if (players_count < 1) {
        players_count = 1;
    } else if (players_count > OB_MAX_PLAYERS) {
        players_count = OB_MAX_PLAYERS;
    }

    memset(game, 0, sizeof(*game));
    game->players_count = players_count;
    game->round_id = round_id;
    game->next_order_id = 1;
    game->next_board_id = 1;
    game->remaining_ms = OB_ROUND_MS;

    for (int i = 0; i < OB_MAX_PLAYERS; ++i) {
        game->players[i].id = i + 1;
        game->players[i].x = k_spawn_x[i];
        game->players[i].y = k_spawn_y;
        game->players[i].stamina_ms = OB_STAMINA_MAX_MS;
        game->players[i].held = ob_item_none();
    }

    ob_world_init_stations(game);
    ob_order_init_round(game);
}

static bool player_holding_restart(const struct ob_player *player) {
    return (player->input_mask & OB_BTN_RESTART_MASK) == OB_BTN_RESTART_MASK;
}

static bool update_restart(struct ob_game *game) {
    for (int i = 0; i < game->players_count; ++i) {
        if (!player_holding_restart(&game->players[i])) {
            game->restart_armed[i] = true;
            continue;
        }
        if (game->restart_armed[i]) {
            return true;
        }
    }
    return false;
}

static void advance_round(struct ob_game *game, int step_ms) {
    game->remaining_ms -= step_ms;
    if (game->remaining_ms > 0) {
        return;
    }

    game->remaining_ms = 0;
    game->game_over = true;
    for (int i = 0; i < game->players_count; ++i) {
        game->players[i].dashing = false;
        game->restart_armed[i] = !player_holding_restart(&game->players[i]);
    }
}

// ---------------------------------------------------------------------------
// Game lifecycle
// ---------------------------------------------------------------------------

void ob_game_init(struct ob_game *game, int players_count) {
    init_round(game, players_count, 1);
}

void ob_game_apply_action(struct ob_game *game, int player_index) {
    if (game->game_over) {
        return;
    }
    if (player_index < 0 || player_index >= game->players_count) {
        return;
    }
    ob_station_interact(game, &game->players[player_index]);
}

bool ob_game_step(struct ob_game *game, int step_ms) {
    if (game->game_over) {
        if (update_restart(game)) {
            init_round(game, game->players_count, game->round_id + 1);
            return true;
        }
        return false;
    }

    for (int i = 0; i < game->players_count; ++i) {
        ob_player_update(game, &game->players[i], step_ms);
    }
    ob_station_update_all(game, step_ms);
    advance_round(game, step_ms);
    return false;
}
