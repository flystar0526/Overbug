#include "overbug/types.h"

#include <string.h>

// ---------------------------------------------------------------------------
// Enum stringizers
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

// ---------------------------------------------------------------------------
// Item and board helpers
// ---------------------------------------------------------------------------

struct ob_item ob_item_none(void) {
    struct ob_item item;
    memset(&item, 0, sizeof(item));
    item.kind = OB_ITEM_NONE;
    return item;
}

struct ob_item ob_item_material(enum ob_component component) {
    struct ob_item item = ob_item_none();
    item.kind = OB_ITEM_MATERIAL;
    item.data.material = component;
    return item;
}

struct ob_item ob_item_board(const struct ob_board *board) {
    struct ob_item item = ob_item_none();
    item.kind = OB_ITEM_BOARD;
    item.data.board = *board;
    return item;
}

bool ob_item_is_empty(const struct ob_item *item) {
    return item->kind == OB_ITEM_NONE;
}

struct ob_board ob_board_make_raw(int board_id) {
    struct ob_board board;
    memset(&board, 0, sizeof(board));
    board.id = board_id;
    board.state = OB_BOARD_RAW;
    board.locked_order_id = 0;
    return board;
}

bool ob_board_is_finalized(enum ob_board_state state) {
    return state == OB_BOARD_PASSED || state == OB_BOARD_FAILED;
}

bool ob_board_is_modifiable(enum ob_board_state state) {
    return state == OB_BOARD_RAW || state == OB_BOARD_SOLDERING || state == OB_BOARD_READY_TO_TEST;
}
