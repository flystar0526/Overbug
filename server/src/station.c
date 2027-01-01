#include "overbug/station.h"

#include <stddef.h>
#include <string.h>

#include "overbug/order.h"
#include "overbug/world.h"

// ---------------------------------------------------------------------------
// Progress helper
// ---------------------------------------------------------------------------

static float timer_progress(int remaining_ms, int total_ms) {
    return ob_world_clampf(1.0f - (float)remaining_ms / (float)total_ms, 0.0f, 1.0f);
}

// ---------------------------------------------------------------------------
// Pick helpers (hands empty)
// ---------------------------------------------------------------------------

static struct ob_item pick_from_table(struct ob_station *station) {
    struct ob_item picked = station->state.table.item;
    station->state.table.item = ob_item_none();
    return picked;
}

static struct ob_item pick_from_welder(struct ob_station *station) {
    if (!station->state.welder.has_board || station->state.welder.has_pending_material) {
        return ob_item_none();
    }

    struct ob_item picked = ob_item_board(&station->state.welder.board);
    station->state.welder.has_board = false;
    memset(&station->state.welder.board, 0, sizeof(station->state.welder.board));
    station->state.welder.remaining_ms = 0;
    return picked;
}

static struct ob_item pick_from_verifier(struct ob_station *station) {
    if (!station->state.verifier.has_board) {
        return ob_item_none();
    }
    if (!ob_board_is_finalized(station->state.verifier.board.state)) {
        return ob_item_none();
    }

    struct ob_item picked = ob_item_board(&station->state.verifier.board);
    station->state.verifier.has_board = false;
    memset(&station->state.verifier.board, 0, sizeof(station->state.verifier.board));
    station->state.verifier.remaining_ms = 0;
    return picked;
}

static struct ob_item pick_from_station(struct ob_game *game, struct ob_station *station) {
    switch (station->type) {
    case OB_STATION_MATERIAL_BIN:
        return ob_item_material(station->state.material_bin.component);
    case OB_STATION_INTAKE: {
        struct ob_board board = ob_board_make_raw(game->next_board_id++);
        return ob_item_board(&board);
    }
    case OB_STATION_TABLE:
        return pick_from_table(station);
    case OB_STATION_WELDER:
        return pick_from_welder(station);
    case OB_STATION_VERIFIER:
        return pick_from_verifier(station);
    case OB_STATION_SHIPPING:
    case OB_STATION_TRASH:
        return ob_item_none();
    }
    return ob_item_none();
}

// ---------------------------------------------------------------------------
// Drop helpers (holding item)
// ---------------------------------------------------------------------------

static bool drop_to_table(struct ob_station *station, const struct ob_item *item) {
    if (!ob_item_is_empty(&station->state.table.item)) {
        return false;
    }
    station->state.table.item = *item;
    return true;
}

static bool drop_to_welder(struct ob_station *station, const struct ob_item *item) {
    if (item->kind == OB_ITEM_BOARD) {
        if (station->state.welder.has_board || !ob_board_is_modifiable(item->data.board.state)) {
            return false;
        }
        station->state.welder.has_board = true;
        station->state.welder.board = item->data.board;
        station->state.welder.board.state = OB_BOARD_SOLDERING;
        station->state.welder.remaining_ms = 0;
        return true;
    }

    if (item->kind == OB_ITEM_MATERIAL) {
        if (!station->state.welder.has_board || station->state.welder.has_pending_material) {
            return false;
        }
        station->state.welder.board.state = OB_BOARD_SOLDERING;
        station->state.welder.has_pending_material = true;
        station->state.welder.pending_material = item->data.material;
        station->state.welder.remaining_ms = OB_SOLDER_MS;
        return true;
    }

    return false;
}

static bool drop_to_verifier(struct ob_station *station, const struct ob_item *item) {
    if (item->kind != OB_ITEM_BOARD || station->state.verifier.has_board) {
        return false;
    }
    if (!ob_board_is_modifiable(item->data.board.state)) {
        return false;
    }
    station->state.verifier.has_board = true;
    station->state.verifier.board = item->data.board;
    station->state.verifier.remaining_ms = OB_INSPECTION_MS;
    return true;
}

static bool drop_to_shipping(struct ob_game *game, const struct ob_item *item) {
    if (item->kind != OB_ITEM_BOARD) {
        return false;
    }
    return ob_order_try_ship(game, &item->data.board);
}

static bool drop_to_trash(struct ob_game *game, const struct ob_item *item) {
    if (ob_item_is_empty(item)) {
        return false;
    }
    if (item->kind == OB_ITEM_BOARD && item->data.board.locked_order_id != 0) {
        return false;
    }
    game->recycled += 1;
    return true;
}

static bool drop_to_station(struct ob_game *game, struct ob_station *station,
                            const struct ob_item *item) {
    switch (station->type) {
    case OB_STATION_TABLE:
        return drop_to_table(station, item);
    case OB_STATION_WELDER:
        return drop_to_welder(station, item);
    case OB_STATION_VERIFIER:
        return drop_to_verifier(station, item);
    case OB_STATION_SHIPPING:
        return drop_to_shipping(game, item);
    case OB_STATION_TRASH:
        return drop_to_trash(game, item);
    case OB_STATION_MATERIAL_BIN:
    case OB_STATION_INTAKE:
        return false;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Timed station helpers
// ---------------------------------------------------------------------------

static bool has_adjacent_solderer(struct ob_game *game, const struct ob_station *station) {
    for (int i = 0; i < game->players_count; ++i) {
        const struct ob_player *player = &game->players[i];
        if ((player->input_mask & OB_BTN_SOLDER) == 0U) {
            continue;
        }
        if (ob_world_nearest_station(game, player->x, player->y, OB_INTERACT_DISTANCE) == station) {
            return true;
        }
    }
    return false;
}

static void finish_welder(struct ob_station *station) {
    enum ob_component component = station->state.welder.pending_material;
    station->state.welder.board.counts[component] += 1;
    station->state.welder.board.state = OB_BOARD_READY_TO_TEST;
    station->state.welder.has_pending_material = false;
    station->state.welder.remaining_ms = 0;
}

static void step_welder(struct ob_game *game, struct ob_station *station, int step_ms) {
    if (!ob_station_welder_is_active(station) || !has_adjacent_solderer(game, station)) {
        return;
    }

    station->state.welder.remaining_ms -= step_ms;
    if (station->state.welder.remaining_ms <= 0) {
        finish_welder(station);
    }
}

static void finish_verifier(struct ob_game *game, struct ob_station *station) {
    station->state.verifier.remaining_ms = 0;
    if (ob_order_try_lock(game, &station->state.verifier.board)) {
        station->state.verifier.board.state = OB_BOARD_PASSED;
        return;
    }
    station->state.verifier.board.state = OB_BOARD_FAILED;
}

static void step_verifier(struct ob_game *game, struct ob_station *station, int step_ms) {
    if (!ob_station_verifier_is_active(station)) {
        return;
    }

    station->state.verifier.remaining_ms -= step_ms;
    if (station->state.verifier.remaining_ms <= 0) {
        finish_verifier(game, station);
    }
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

void ob_station_interact(struct ob_game *game, struct ob_player *player) {
    struct ob_station *station =
        ob_world_nearest_station(game, player->x, player->y, OB_INTERACT_DISTANCE);
    if (station == NULL) {
        return;
    }

    if (ob_item_is_empty(&player->held)) {
        player->held = pick_from_station(game, station);
        return;
    }

    if (drop_to_station(game, station, &player->held)) {
        player->held = ob_item_none();
    }
}

void ob_station_update_all(struct ob_game *game, int step_ms) {
    for (int i = 0; i < game->station_count; ++i) {
        struct ob_station *station = &game->stations[i];
        switch (station->type) {
        case OB_STATION_WELDER:
            step_welder(game, station, step_ms);
            break;
        case OB_STATION_VERIFIER:
            step_verifier(game, station, step_ms);
            break;
        default:
            break;
        }
    }
}

bool ob_station_welder_is_active(const struct ob_station *station) {
    if (station->type != OB_STATION_WELDER) {
        return false;
    }
    return station->state.welder.has_board && station->state.welder.has_pending_material;
}

bool ob_station_player_is_soldering(struct ob_game *game, const struct ob_player *player) {
    if ((player->input_mask & OB_BTN_SOLDER) == 0U) {
        return false;
    }
    const struct ob_station *station =
        ob_world_nearest_station(game, player->x, player->y, OB_INTERACT_DISTANCE);
    return station != NULL && ob_station_welder_is_active(station);
}

float ob_station_welder_progress(const struct ob_station *station) {
    if (!ob_station_welder_is_active(station)) {
        return 0.0f;
    }
    return timer_progress(station->state.welder.remaining_ms, OB_SOLDER_MS);
}

bool ob_station_verifier_is_active(const struct ob_station *station) {
    if (station->type != OB_STATION_VERIFIER || !station->state.verifier.has_board) {
        return false;
    }
    return ob_board_is_modifiable(station->state.verifier.board.state);
}

float ob_station_verifier_progress(const struct ob_station *station) {
    if (!ob_station_verifier_is_active(station)) {
        return 0.0f;
    }
    return timer_progress(station->state.verifier.remaining_ms, OB_INSPECTION_MS);
}
