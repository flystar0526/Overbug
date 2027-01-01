#ifndef OVERBUG_SERVER_INPUT_H
#define OVERBUG_SERVER_INPUT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "overbug/types.h"

// ---------------------------------------------------------------------------
// Constants & Types
// ---------------------------------------------------------------------------

#define OB_INPUT_WATCHDOG_MS 500ULL

struct ob_input_state {
    uint8_t mask[OB_MAX_PLAYERS];
    uint8_t last_mask[OB_MAX_PLAYERS];
    bool fresh[OB_MAX_PLAYERS];
    bool seen[OB_MAX_PLAYERS];
    uint64_t last_seen_ms[OB_MAX_PLAYERS];
    int action_queue[OB_MAX_PLAYERS];
    size_t action_count;
};

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

void ob_input_init(struct ob_input_state *in);

/*
 * Resets active held masks, watchdog timestamps, and queued actions for a new
 * Round while preserving last_mask so buttons still held across Round Restart
 * do not synthesize a spurious rising-edge ACTION press.
 */
void ob_input_reset_round(struct ob_input_state *in);

/* Discards all queued ACTION events without altering held button masks. */
void ob_input_clear_actions(struct ob_input_state *in);

/*
 * Updates held button mask, records monotonic arrival time in milliseconds,
 * and enqueues one rising-edge ACTION per player in arrival order.
 */
void ob_input_apply_packet(struct ob_input_state *in, int players_count, uint8_t player_id,
                           uint8_t button_mask, uint64_t now_ms);

/*
 * Clears held buttons and queued actions independently for each player whose
 * last OBIN packet arrived strictly more than timeout_ms before now_ms.
 */
void ob_input_expire_stale(struct ob_input_state *in, int players_count, uint64_t now_ms,
                           uint64_t timeout_ms);

/* Copies updated held button masks into game->players[].input_mask. */
void ob_input_sync_to_game(struct ob_input_state *in, struct ob_game *game);

/*
 * Copies queued rising-edge ACTION player indices in arrival order into out_players
 * and clears the queue for the next tick. Returns the number of entries written.
 */
size_t ob_input_pop_tick_actions(struct ob_input_state *in, int *out_players, size_t max_players);

#endif /* OVERBUG_SERVER_INPUT_H */
