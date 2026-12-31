#include "overbug/mailbox.h"

#include <string.h>

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

bool ob_mailbox_init(struct ob_mailbox *mb) {
    if (mb == NULL) {
        return false;
    }
    memset(mb, 0, sizeof(*mb));

    if (pthread_mutex_init(&mb->lock, NULL) != 0) {
        return false;
    }
    if (pthread_cond_init(&mb->ready, NULL) != 0) {
        pthread_mutex_destroy(&mb->lock);
        return false;
    }
    return true;
}

void ob_mailbox_destroy(struct ob_mailbox *mb) {
    if (mb == NULL) {
        return;
    }
    pthread_cond_destroy(&mb->ready);
    pthread_mutex_destroy(&mb->lock);
}

void ob_mailbox_close(struct ob_mailbox *mb) {
    if (mb == NULL) {
        return;
    }
    if (pthread_mutex_lock(&mb->lock) != 0) {
        return;
    }
    mb->closed = true;
    pthread_cond_broadcast(&mb->ready);
    pthread_mutex_unlock(&mb->lock);
}

// ---------------------------------------------------------------------------
// Snapshot transfer
// ---------------------------------------------------------------------------

bool ob_mailbox_publish(struct ob_mailbox *mb, const struct ob_game *game, uint64_t tick_id) {
    if (mb == NULL || game == NULL) {
        return false;
    }
    if (pthread_mutex_lock(&mb->lock) != 0) {
        return false;
    }
    if (mb->closed) {
        pthread_mutex_unlock(&mb->lock);
        return false;
    }

    mb->snapshot = *game;
    mb->tick_id = tick_id;
    mb->has_snapshot = true;
    pthread_cond_signal(&mb->ready);
    pthread_mutex_unlock(&mb->lock);
    return true;
}

bool ob_mailbox_take(struct ob_mailbox *mb, struct ob_game *out_game, uint64_t *out_tick_id) {
    if (mb == NULL || out_game == NULL || out_tick_id == NULL) {
        return false;
    }
    if (pthread_mutex_lock(&mb->lock) != 0) {
        return false;
    }

    while (!mb->has_snapshot && !mb->closed) {
        pthread_cond_wait(&mb->ready, &mb->lock);
    }
    if (!mb->has_snapshot) {
        pthread_mutex_unlock(&mb->lock);
        return false;
    }

    *out_game = mb->snapshot;
    *out_tick_id = mb->tick_id;
    mb->has_snapshot = false;
    pthread_mutex_unlock(&mb->lock);
    return true;
}
