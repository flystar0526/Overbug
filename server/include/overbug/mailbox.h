#ifndef OVERBUG_SERVER_MAILBOX_H
#define OVERBUG_SERVER_MAILBOX_H

#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>

#include "overbug/types.h"

/*
 * Single-slot overwriting latest-state mailbox between the game and tx threads.
 */
struct ob_mailbox {
    pthread_mutex_t lock;
    pthread_cond_t ready;
    struct ob_game snapshot;
    uint64_t tick_id;
    bool has_snapshot;
    bool closed;
};

bool ob_mailbox_init(struct ob_mailbox *mb);
void ob_mailbox_destroy(struct ob_mailbox *mb);
bool ob_mailbox_publish(struct ob_mailbox *mb, const struct ob_game *game, uint64_t tick_id);
bool ob_mailbox_take(struct ob_mailbox *mb, struct ob_game *out_game, uint64_t *out_tick_id);
void ob_mailbox_close(struct ob_mailbox *mb);

#endif /* OVERBUG_SERVER_MAILBOX_H */
