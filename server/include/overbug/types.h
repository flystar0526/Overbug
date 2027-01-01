#ifndef OVERBUG_SERVER_TYPES_H
#define OVERBUG_SERVER_TYPES_H

#include <stdbool.h>
#include <stdint.h>

#include "overbug/protocol.h"

// ---------------------------------------------------------------------------
// Simulation constants
// ---------------------------------------------------------------------------

#define OB_WORLD_WIDTH 1280.0f
#define OB_WORLD_HEIGHT 720.0f
#define OB_FLOOR_X 70.0f
#define OB_FLOOR_Y 96.0f
#define OB_FLOOR_W 1140.0f
#define OB_FLOOR_H 540.0f

#define OB_STATION_COUNT 16
#define OB_ORDER_COUNT 3

#define OB_PLAYER_RADIUS 18.0f
#define OB_PLAYER_SPEED 185.0f
#define OB_MOVE_STEP_SECONDS (1.0f / 60.0f)
#define OB_INTERACT_DISTANCE 54.0f

#define OB_STEP_MS 50
#define OB_ROUND_MS 180000
#define OB_SOLDER_MS 2000
#define OB_INSPECTION_MS 4000

#define OB_STAMINA_MAX_MS 2000
#define OB_STAMINA_RECOVER_MS 600
#define OB_DASH_SPEED_MULT 1.8f

// ---------------------------------------------------------------------------
// Domain enumerations
// ---------------------------------------------------------------------------

enum ob_component {
    OB_COMP_RESISTOR = 0,
    OB_COMP_CAPACITOR = 1,
    OB_COMP_INDUCTOR = 2,
    OB_COMP_COUNT = 3,
};

enum ob_item_kind {
    OB_ITEM_NONE = 0,
    OB_ITEM_MATERIAL,
    OB_ITEM_BOARD,
};

enum ob_board_state {
    OB_BOARD_RAW = 0,
    OB_BOARD_SOLDERING,
    OB_BOARD_READY_TO_TEST,
    OB_BOARD_PASSED,
    OB_BOARD_FAILED,
};

enum ob_station_type {
    OB_STATION_MATERIAL_BIN = 0,
    OB_STATION_INTAKE,
    OB_STATION_TABLE,
    OB_STATION_WELDER,
    OB_STATION_VERIFIER,
    OB_STATION_SHIPPING,
    OB_STATION_TRASH,
};

// ---------------------------------------------------------------------------
// Game state types
// ---------------------------------------------------------------------------

struct ob_rect {
    float x;
    float y;
    float w;
    float h;
};

struct ob_board {
    int id;
    int counts[OB_COMP_COUNT];
    enum ob_board_state state;
    int locked_order_id;
};

struct ob_item {
    enum ob_item_kind kind;
    union {
        enum ob_component material;
        struct ob_board board;
    } data;
};

struct ob_order {
    int id;
    int req[OB_COMP_COUNT];
    int locked_board_id;
};

struct ob_station {
    const char *id;
    enum ob_station_type type;
    struct ob_rect bounds;
    union {
        struct {
            enum ob_component component;
        } material_bin;
        struct {
            struct ob_item item;
        } table;
        struct {
            bool has_board;
            struct ob_board board;
            bool has_pending_material;
            enum ob_component pending_material;
            int remaining_ms;
        } welder;
        struct {
            bool has_board;
            struct ob_board board;
            int remaining_ms;
        } verifier;
    } state;
};

struct ob_player {
    int id;
    float x;
    float y;
    uint8_t input_mask;
    int stamina_ms;
    bool dashing;
    bool exhausted;
    struct ob_item held;
};

struct ob_game {
    struct ob_player players[OB_MAX_PLAYERS];
    int players_count;
    struct ob_station stations[OB_STATION_COUNT];
    int station_count;
    struct ob_order orders[OB_ORDER_COUNT];
    int order_count;
    int next_order_id;
    int next_board_id;
    int round_id;
    int score;
    int completed;
    int recycled;
    int remaining_ms;
    bool game_over;
    bool restart_armed[OB_MAX_PLAYERS];
    uint64_t rng_state;
};

// ---------------------------------------------------------------------------
// Type name and item helpers
// ---------------------------------------------------------------------------

const char *ob_component_name(enum ob_component component);
const char *ob_board_state_name(enum ob_board_state state);
const char *ob_station_type_name(enum ob_station_type type);

struct ob_item ob_item_none(void);
struct ob_item ob_item_material(enum ob_component component);
struct ob_item ob_item_board(const struct ob_board *board);
bool ob_item_is_empty(const struct ob_item *item);

/* Constructs a fresh raw board with zero soldered components and no order lock. */
struct ob_board ob_board_make_raw(int board_id);

/* Returns true if the board has finished verification (passed or failed). */
bool ob_board_is_finalized(enum ob_board_state state);

/* Returns true if the board can still be soldered or sent to a verifier. */
bool ob_board_is_modifiable(enum ob_board_state state);

#endif /* OVERBUG_SERVER_TYPES_H */
