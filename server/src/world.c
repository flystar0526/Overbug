#include "overbug/world.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

// ---------------------------------------------------------------------------
// Station layout table
// ---------------------------------------------------------------------------

struct ob_station_layout_entry {
    const char *id;
    enum ob_station_type type;
    struct ob_rect bounds;
    enum ob_component component;
};

static const struct ob_station_layout_entry k_station_layout[OB_STATION_COUNT] = {
    {"bin_resistor", OB_STATION_MATERIAL_BIN, {92.0f, 160.0f, 92.0f, 62.0f}, OB_COMP_RESISTOR},
    {"bin_capacitor", OB_STATION_MATERIAL_BIN, {92.0f, 246.0f, 92.0f, 62.0f}, OB_COMP_CAPACITOR},
    {"bin_inductor", OB_STATION_MATERIAL_BIN, {92.0f, 332.0f, 92.0f, 62.0f}, OB_COMP_INDUCTOR},
    {"trash", OB_STATION_TRASH, {92.0f, 542.0f, 112.0f, 68.0f}, OB_COMP_RESISTOR},
    {"intake", OB_STATION_INTAKE, {1058.0f, 542.0f, 112.0f, 68.0f}, OB_COMP_RESISTOR},
    {"shipping", OB_STATION_SHIPPING, {1092.0f, 286.0f, 92.0f, 84.0f}, OB_COMP_RESISTOR},
    {"welder_1", OB_STATION_WELDER, {304.0f, 542.0f, 132.0f, 68.0f}, OB_COMP_RESISTOR},
    {"welder_2", OB_STATION_WELDER, {474.0f, 542.0f, 132.0f, 68.0f}, OB_COMP_RESISTOR},
    {"welder_3", OB_STATION_WELDER, {574.0f, 118.0f, 132.0f, 68.0f}, OB_COMP_RESISTOR},
    {"verifier_1", OB_STATION_VERIFIER, {786.0f, 118.0f, 136.0f, 68.0f}, OB_COMP_RESISTOR},
    {"verifier_2", OB_STATION_VERIFIER, {954.0f, 118.0f, 136.0f, 68.0f}, OB_COMP_RESISTOR},
    {"table_1", OB_STATION_TABLE, {230.0f, 118.0f, 100.0f, 60.0f}, OB_COMP_RESISTOR},
    {"table_2", OB_STATION_TABLE, {354.0f, 118.0f, 100.0f, 60.0f}, OB_COMP_RESISTOR},
    {"table_3", OB_STATION_TABLE, {646.0f, 542.0f, 100.0f, 68.0f}, OB_COMP_RESISTOR},
    {"table_4", OB_STATION_TABLE, {776.0f, 542.0f, 100.0f, 68.0f}, OB_COMP_RESISTOR},
    {"table_5", OB_STATION_TABLE, {906.0f, 542.0f, 100.0f, 68.0f}, OB_COMP_RESISTOR},
};

// ---------------------------------------------------------------------------
// World layout and initialization
// ---------------------------------------------------------------------------

struct ob_rect ob_world_floor(void) {
    return (struct ob_rect){
        .x = OB_FLOOR_X,
        .y = OB_FLOOR_Y,
        .w = OB_FLOOR_W,
        .h = OB_FLOOR_H,
    };
}

void ob_world_init_stations(struct ob_game *game) {
    game->station_count = OB_STATION_COUNT;

    for (int i = 0; i < OB_STATION_COUNT; ++i) {
        const struct ob_station_layout_entry *entry = &k_station_layout[i];
        struct ob_station *station = &game->stations[i];

        memset(station, 0, sizeof(*station));
        station->id = entry->id;
        station->type = entry->type;
        station->bounds = entry->bounds;

        if (station->type == OB_STATION_MATERIAL_BIN) {
            station->state.material_bin.component = entry->component;
        } else if (station->type == OB_STATION_TABLE) {
            station->state.table.item = ob_item_none();
        }
    }
}

// ---------------------------------------------------------------------------
// Geometry and collision helpers
// ---------------------------------------------------------------------------

float ob_world_clampf(float value, float low, float high) {
    if (value < low) {
        return low;
    }
    if (value > high) {
        return high;
    }
    return value;
}

float ob_world_distance_to_rect(float px, float py, const struct ob_rect *rect) {
    float closest_x = ob_world_clampf(px, rect->x, rect->x + rect->w);
    float closest_y = ob_world_clampf(py, rect->y, rect->y + rect->h);
    float dx = px - closest_x;
    float dy = py - closest_y;

    return sqrtf(dx * dx + dy * dy);
}

bool ob_world_hits_any_station(const struct ob_game *game, float px, float py, float radius) {
    for (int i = 0; i < game->station_count; ++i) {
        if (ob_world_distance_to_rect(px, py, &game->stations[i].bounds) < radius) {
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// Type name and item helpers
// ---------------------------------------------------------------------------

const char *ob_component_name(enum ob_component component) {
    switch (component) {
    case OB_COMP_RESISTOR:
        return "resistor";
    case OB_COMP_CAPACITOR:
        return "capacitor";
    case OB_COMP_INDUCTOR:
        return "inductor";
    default:
        return "unknown";
    }
}

const char *ob_board_state_name(enum ob_board_state state) {
    switch (state) {
    case OB_BOARD_RAW:
        return "raw";
    case OB_BOARD_SOLDERING:
        return "soldering";
    case OB_BOARD_READY_TO_TEST:
        return "ready_to_test";
    case OB_BOARD_PASSED:
        return "passed";
    case OB_BOARD_FAILED:
        return "failed";
    default:
        return "unknown";
    }
}

const char *ob_station_type_name(enum ob_station_type type) {
    switch (type) {
    case OB_STATION_MATERIAL_BIN:
        return "material_bin";
    case OB_STATION_INTAKE:
        return "intake";
    case OB_STATION_TABLE:
        return "table";
    case OB_STATION_WELDER:
        return "welder";
    case OB_STATION_VERIFIER:
        return "verifier";
    case OB_STATION_SHIPPING:
        return "shipping";
    case OB_STATION_TRASH:
        return "trash";
    default:
        return "unknown";
    }
}

struct ob_item ob_item_none(void) {
    struct ob_item item;
    memset(&item, 0, sizeof(item));
    item.kind = OB_ITEM_NONE;
    return item;
}
