#include <pthread.h>
#include <time.h>

#include "overbug/game.h"
#include "overbug/mailbox.h"
#include "test_runner.h"

// ---------------------------------------------------------------------------
// Concurrency Test Helpers
// ---------------------------------------------------------------------------

struct waiter_args {
    struct ob_mailbox *mb;
    pthread_mutex_t ready_lock;
    pthread_cond_t ready_cond;
    bool started;
    bool take_result;
};

static void *waiter_thread(void *arg) {
    struct waiter_args *ctx = (struct waiter_args *)arg;
    struct ob_game out;
    uint64_t tick_id = 0;

    pthread_mutex_lock(&ctx->ready_lock);
    ctx->started = true;
    pthread_cond_signal(&ctx->ready_cond);
    pthread_mutex_unlock(&ctx->ready_lock);

    ctx->take_result = ob_mailbox_take(ctx->mb, &out, &tick_id);
    return NULL;
}

// ---------------------------------------------------------------------------
// Mailbox Behavior Tests
// ---------------------------------------------------------------------------

static void test_mailbox_overwrites_unread_snapshot_with_latest(void) {
    struct ob_mailbox mb;
    struct ob_game first;
    struct ob_game second;
    struct ob_game out;
    uint64_t tick_id = 0;

    OB_ASSERT(ob_mailbox_init(&mb));
    ob_game_init(&first, 1);
    ob_game_init(&second, 2);
    first.score = 10;
    second.score = 95;

    OB_ASSERT(ob_mailbox_publish(&mb, &first, 1U));
    OB_ASSERT(ob_mailbox_publish(&mb, &second, 7U));

    OB_ASSERT(ob_mailbox_take(&mb, &out, &tick_id));
    OB_ASSERT_EQ_INT(7, (long long)tick_id);
    OB_ASSERT_EQ_INT(95, out.score);
    OB_ASSERT_EQ_INT(2, out.players_count);

    ob_mailbox_close(&mb);
    OB_ASSERT(!ob_mailbox_take(&mb, &out, &tick_id));
    ob_mailbox_destroy(&mb);
}

static void test_mailbox_close_wakes_blocked_consumer(void) {
    struct ob_mailbox mb;
    struct waiter_args ctx = {
        .mb = &mb,
        .ready_lock = PTHREAD_MUTEX_INITIALIZER,
        .ready_cond = PTHREAD_COND_INITIALIZER,
        .started = false,
        .take_result = true,
    };
    pthread_t thread;

    OB_ASSERT(ob_mailbox_init(&mb));
    OB_ASSERT_EQ_INT(0, pthread_create(&thread, NULL, waiter_thread, &ctx));

    pthread_mutex_lock(&ctx.ready_lock);
    while (!ctx.started) {
        pthread_cond_wait(&ctx.ready_cond, &ctx.ready_lock);
    }
    pthread_mutex_unlock(&ctx.ready_lock);

    /* Give the consumer a brief window to enter pthread_cond_wait inside ob_mailbox_take. */
    struct timespec pause = {.tv_sec = 0, .tv_nsec = 5000000L};
    nanosleep(&pause, NULL);

    ob_mailbox_close(&mb);
    OB_ASSERT_EQ_INT(0, pthread_join(thread, NULL));
    OB_ASSERT(!ctx.take_result);

    struct ob_game game;
    ob_game_init(&game, 1);
    OB_ASSERT(!ob_mailbox_publish(&mb, &game, 1U));

    pthread_cond_destroy(&ctx.ready_cond);
    pthread_mutex_destroy(&ctx.ready_lock);
    ob_mailbox_destroy(&mb);
}

// ---------------------------------------------------------------------------
// Test Suite Entrypoint
// ---------------------------------------------------------------------------

void ob_run_mailbox_tests(void) {
    OB_RUN_TEST(test_mailbox_overwrites_unread_snapshot_with_latest);
    OB_RUN_TEST(test_mailbox_close_wakes_blocked_consumer);
}
