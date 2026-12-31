#include "overbug/serializer.h"

#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>

#include "overbug/world.h"

// ---------------------------------------------------------------------------
// JSON buffer writer
// ---------------------------------------------------------------------------

struct ob_json_writer {
    char *buf;
    size_t cap;
    size_t len;
    bool overflow;
};

static void writer_append(struct ob_json_writer *w, const char *fmt, ...) {
    if (w->overflow) {
        return;
    }

    size_t remaining = w->cap - w->len;
    if (remaining == 0) {
        w->overflow = true;
        return;
    }

    va_list args;
    va_start(args, fmt);
    int written = vsnprintf(w->buf + w->len, remaining, fmt, args);
    va_end(args);

    if (written < 0 || (size_t)written >= remaining) {
        w->overflow = true;
        return;
    }
    w->len += (size_t)written;
}

// ---------------------------------------------------------------------------
// Station progress helpers
// ---------------------------------------------------------------------------

static float timer_progress(int remaining_ms, int total_ms) {
    return ob_world_clampf(1.0f - (float)remaining_ms / (float)total_ms, 0.0f, 1.0f);
}

static bool board_is_inspectable(enum ob_board_state state) {
    return state == OB_BOARD_RAW || state == OB_BOARD_SOLDERING || state == OB_BOARD_READY_TO_TEST;
}

// ---------------------------------------------------------------------------
// Entity serializers
// ---------------------------------------------------------------------------

static void write_board(struct ob_json_writer *w, const struct ob_board *board) {
    writer_append(w,
                  "{\"kind\":\"board\",\"board_id\":%d,\"state\":\"%s\","
                  "\"counts\":[%d,%d,%d],\"locked_order_id\":%d}",
                  board->id, ob_board_state_name(board->state), board->counts[0], board->counts[1],
                  board->counts[2], board->locked_order_id);
}

static void write_material(struct ob_json_writer *w, enum ob_component component) {
    writer_append(w, "{\"kind\":\"material\",\"component\":\"%s\"}", ob_component_name(component));
}

static void write_item(struct ob_json_writer *w, const struct ob_item *item) {
    switch (item->kind) {
    case OB_ITEM_NONE:
        writer_append(w, "null");
        break;
    case OB_ITEM_MATERIAL:
        write_material(w, item->data.material);
        break;
    case OB_ITEM_BOARD:
        write_board(w, &item->data.board);
        break;
    }
}

static void write_station(struct ob_json_writer *w, const struct ob_station *station) {
    writer_append(w, "{\"id\":\"%s\",\"type\":\"%s\",\"x\":%.1f,\"y\":%.1f,\"w\":%.1f,\"h\":%.1f",
                  station->id, ob_station_type_name(station->type), station->bounds.x,
                  station->bounds.y, station->bounds.w, station->bounds.h);

    switch (station->type) {
    case OB_STATION_MATERIAL_BIN:
        writer_append(w, ",\"component\":\"%s\"",
                      ob_component_name(station->state.material_bin.component));
        break;
    case OB_STATION_TABLE:
        writer_append(w, ",\"item\":");
        write_item(w, &station->state.table.item);
        break;
    case OB_STATION_WELDER: {
        bool active = station->state.welder.has_board && station->state.welder.has_pending_material;
        float progress =
            active ? timer_progress(station->state.welder.remaining_ms, OB_SOLDER_MS) : 0.0f;

        writer_append(w, ",\"board\":");
        if (station->state.welder.has_board) {
            write_board(w, &station->state.welder.board);
        } else {
            writer_append(w, "null");
        }
        writer_append(w, ",\"pending_material\":");
        if (station->state.welder.has_pending_material) {
            write_material(w, station->state.welder.pending_material);
        } else {
            writer_append(w, "null");
        }
        writer_append(w, ",\"progress\":%.3f", progress);
        break;
    }
    case OB_STATION_VERIFIER: {
        bool active = station->state.verifier.has_board &&
                      board_is_inspectable(station->state.verifier.board.state);
        float progress =
            active ? timer_progress(station->state.verifier.remaining_ms, OB_INSPECTION_MS) : 0.0f;

        writer_append(w, ",\"item\":");
        if (station->state.verifier.has_board) {
            write_board(w, &station->state.verifier.board);
        } else {
            writer_append(w, "null");
        }
        writer_append(w, ",\"progress\":%.3f", progress);
        break;
    }
    case OB_STATION_INTAKE:
    case OB_STATION_SHIPPING:
    case OB_STATION_TRASH:
        break;
    }

    writer_append(w, "}");
}

static void write_player(struct ob_json_writer *w, const struct ob_player *player) {
    writer_append(w,
                  "{\"id\":%d,\"x\":%.1f,\"y\":%.1f,\"stamina_ms\":%d,"
                  "\"stamina_max_ms\":%d,\"dashing\":%s,\"exhausted\":%s,\"held\":",
                  player->id, player->x, player->y, player->stamina_ms, OB_STAMINA_MAX_MS,
                  player->dashing ? "true" : "false", player->exhausted ? "true" : "false");
    write_item(w, &player->held);
    writer_append(w, "}");
}

static void write_order(struct ob_json_writer *w, const struct ob_order *order) {
    writer_append(w, "{\"id\":%d,\"req\":[%d,%d,%d],\"locked_board_id\":%d}", order->id,
                  order->req[0], order->req[1], order->req[2], order->locked_board_id);
}

// ---------------------------------------------------------------------------
// Public snapshot serializer
// ---------------------------------------------------------------------------

bool ob_serialize_obst(const struct ob_game *game, uint64_t tick_id, char *buf, size_t cap,
                       size_t *out_len) {
    if (out_len != NULL) {
        *out_len = 0;
    }
    if (game == NULL || buf == NULL || cap == 0) {
        return false;
    }

    struct ob_json_writer w = {
        .buf = buf,
        .cap = cap,
        .len = 0,
        .overflow = false,
    };
    struct ob_rect floor = ob_world_floor();

    writer_append(&w,
                  "{\"packet_id\":\"OBST\",\"tick_id\":%" PRIu64 ",\"round_id\":%d,"
                  "\"players_count\":%d,\"remaining_ms\":%d,\"score\":%d,"
                  "\"completed\":%d,\"recycled\":%d,\"game_over\":%s,"
                  "\"world\":{\"width\":%.1f,\"height\":%.1f,"
                  "\"floor\":{\"x\":%.1f,\"y\":%.1f,\"w\":%.1f,\"h\":%.1f}},",
                  tick_id, game->round_id, game->players_count, game->remaining_ms, game->score,
                  game->completed, game->recycled, game->game_over ? "true" : "false",
                  OB_WORLD_WIDTH, OB_WORLD_HEIGHT, floor.x, floor.y, floor.w, floor.h);

    writer_append(&w, "\"stations\":[");
    for (int i = 0; i < game->station_count; ++i) {
        if (i > 0) {
            writer_append(&w, ",");
        }
        write_station(&w, &game->stations[i]);
    }
    writer_append(&w, "],\"players\":[");
    for (int i = 0; i < game->players_count; ++i) {
        if (i > 0) {
            writer_append(&w, ",");
        }
        write_player(&w, &game->players[i]);
    }
    writer_append(&w, "],\"orders\":[");
    for (int i = 0; i < game->order_count; ++i) {
        if (i > 0) {
            writer_append(&w, ",");
        }
        write_order(&w, &game->orders[i]);
    }
    writer_append(&w, "]}");

    if (w.overflow) {
        buf[0] = '\0';
        return false;
    }
    if (out_len != NULL) {
        *out_len = w.len;
    }
    return true;
}
