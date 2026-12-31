#include "overbug/input.h"

#include <string.h>

void ob_input_init(struct ob_input_state *in) {
    memset(in, 0, sizeof(*in));
}

void ob_input_apply_packet(struct ob_input_state *in, int players_count, uint8_t player_id,
                           uint8_t button_mask) {
    if (player_id < 1U || player_id > (uint8_t)players_count ||
        player_id > (uint8_t)OB_MAX_PLAYERS) {
        return;
    }

    int idx = (int)player_id - 1;
    in->mask[idx] = button_mask & (uint8_t)OB_BTN_VALID_MASK;
    in->fresh[idx] = true;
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
