#include "overbug/input.h"

#include <string.h>

// ---------------------------------------------------------------------------
// Internal Helpers
// ---------------------------------------------------------------------------

static bool has_queued_action(const struct ob_input_state *in, int player_index) {
    for (size_t i = 0U; i < in->action_count; ++i) {
        if (in->action_queue[i] == player_index) {
            return true;
        }
    }
    return false;
}

static void clear_player_actions(struct ob_input_state *in, int player_index) {
    size_t kept = 0U;
    for (size_t i = 0U; i < in->action_count; ++i) {
        if (in->action_queue[i] != player_index) {
            in->action_queue[kept++] = in->action_queue[i];
        }
    }
    in->action_count = kept;
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

void ob_input_init(struct ob_input_state *in) {
    memset(in, 0, sizeof(*in));
}

void ob_input_reset_round(struct ob_input_state *in) {
    if (in == NULL) {
        return;
    }
    memset(in->mask, 0, sizeof(in->mask));
    memset(in->fresh, 0, sizeof(in->fresh));
    memset(in->seen, 0, sizeof(in->seen));
    memset(in->last_seen_ms, 0, sizeof(in->last_seen_ms));
    in->action_count = 0U;
}

void ob_input_clear_actions(struct ob_input_state *in) {
    if (in == NULL) {
        return;
    }
    in->action_count = 0U;
}

void ob_input_apply_packet(struct ob_input_state *in, int players_count, uint8_t player_id,
                           uint8_t button_mask, uint64_t now_ms) {
    if (in == NULL || player_id < 1U || player_id > (uint8_t)players_count ||
        player_id > (uint8_t)OB_MAX_PLAYERS) {
        return;
    }

    int idx = (int)player_id - 1;
    uint8_t prev = in->last_mask[idx];
    uint8_t next = button_mask & (uint8_t)OB_BTN_VALID_MASK;
    uint8_t rising = (uint8_t)(next & (uint8_t)(~prev));

    if ((rising & OB_BTN_ACTION) != 0U && !has_queued_action(in, idx) &&
        in->action_count < OB_MAX_PLAYERS) {
        in->action_queue[in->action_count++] = idx;
    }

    in->mask[idx] = next;
    in->last_mask[idx] = next;
    in->fresh[idx] = true;
    in->seen[idx] = true;
    in->last_seen_ms[idx] = now_ms;
}

void ob_input_expire_stale(struct ob_input_state *in, int players_count, uint64_t now_ms,
                           uint64_t timeout_ms) {
    if (in == NULL || players_count <= 0) {
        return;
    }

    int count = players_count < OB_MAX_PLAYERS ? players_count : OB_MAX_PLAYERS;
    for (int i = 0; i < count; ++i) {
        if (!in->seen[i]) {
            continue;
        }
        if (now_ms <= in->last_seen_ms[i] || now_ms - in->last_seen_ms[i] <= timeout_ms) {
            continue;
        }

        in->mask[i] = 0U;
        in->last_mask[i] = 0U;
        in->fresh[i] = true;
        in->seen[i] = false;
        in->last_seen_ms[i] = 0ULL;
        clear_player_actions(in, i);
    }
}

void ob_input_sync_to_game(struct ob_input_state *in, struct ob_game *game) {
    for (int i = 0; i < game->players_count; ++i) {
        if (!in->fresh[i]) {
            continue;
        }
        game->players[i].input_mask = in->mask[i];
        in->fresh[i] = false;
    }
}

size_t ob_input_pop_tick_actions(struct ob_input_state *in, int *out_players, size_t max_players) {
    if (in == NULL || out_players == NULL || max_players == 0U) {
        return 0U;
    }

    size_t count = in->action_count < max_players ? in->action_count : max_players;
    for (size_t i = 0U; i < count; ++i) {
        out_players[i] = in->action_queue[i];
    }

    in->action_count = 0U;
    return count;
}
