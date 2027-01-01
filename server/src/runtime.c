#include "overbug/runtime.h"

#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>

#include "overbug/game.h"
#include "overbug/input.h"
#include "overbug/mailbox.h"
#include "overbug/serializer.h"
#include "overbug/udp.h"

// ---------------------------------------------------------------------------
// Constants & Types
// ---------------------------------------------------------------------------

#define OB_NS_PER_MS 1000000ULL
#define OB_NS_PER_SEC 1000000000ULL
#define OB_STEP_NS ((uint64_t)OB_STEP_MS * OB_NS_PER_MS)

enum {
    OB_POLL_INPUT = 0,
    OB_POLL_TIMER,
    OB_POLL_COUNT,
};

struct ob_runtime {
    const struct ob_config *cfg;
    struct sockaddr_in display_addr;
    int input_fd;
    int output_fd;
    int timer_fd;
    struct ob_mailbox mailbox;
    bool mailbox_ready;
    pthread_t tx_thread;
    bool tx_started;
};

// ---------------------------------------------------------------------------
// Signal Handling
// ---------------------------------------------------------------------------

static volatile sig_atomic_t g_stop_requested = 0;

static void handle_stop_signal(int signum) {
    (void)signum;
    g_stop_requested = 1;
}

static bool install_signal_handlers(void) {
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_handler = handle_stop_signal;
    sigemptyset(&action.sa_mask);

    if (sigaction(SIGINT, &action, NULL) < 0 || sigaction(SIGTERM, &action, NULL) < 0) {
        perror("sigaction");
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Monotonic Clock & Step Timer
// ---------------------------------------------------------------------------

static bool read_monotonic_ns(uint64_t *out_ns) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) < 0) {
        perror("clock_gettime");
        return false;
    }
    *out_ns = (uint64_t)ts.tv_sec * OB_NS_PER_SEC + (uint64_t)ts.tv_nsec;
    return true;
}

static struct timespec ns_to_timespec(uint64_t ns) {
    return (struct timespec){
        .tv_sec = (time_t)(ns / OB_NS_PER_SEC),
        .tv_nsec = (long)(ns % OB_NS_PER_SEC),
    };
}

static int open_step_timer(uint64_t first_ns) {
    int fd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
    if (fd < 0) {
        perror("timerfd_create");
        return -1;
    }

    struct itimerspec spec = {
        .it_value = ns_to_timespec(first_ns),
        .it_interval = ns_to_timespec(OB_STEP_NS),
    };
    if (timerfd_settime(fd, TFD_TIMER_ABSTIME, &spec, NULL) < 0) {
        perror("timerfd_settime");
        close(fd);
        return -1;
    }
    return fd;
}

static bool resync_step_timer(int timer_fd) {
    struct itimerspec spec = {
        .it_value = ns_to_timespec(OB_STEP_NS),
        .it_interval = ns_to_timespec(OB_STEP_NS),
    };
    if (timerfd_settime(timer_fd, 0, &spec, NULL) < 0) {
        perror("timerfd_settime");
        return false;
    }
    return true;
}

static bool drain_timer(int timer_fd, uint64_t *out_expirations) {
    uint64_t count = 0;
    for (;;) {
        ssize_t rc = read(timer_fd, &count, sizeof(count));
        if (rc == (ssize_t)sizeof(count)) {
            *out_expirations = count;
            return true;
        }
        if (rc < 0 && errno == EINTR) {
            continue;
        }
        if (rc < 0 && errno == EAGAIN) {
            *out_expirations = 0;
            return true;
        }
        perror("timerfd read");
        return false;
    }
}

// ---------------------------------------------------------------------------
// State Transmission Worker
// ---------------------------------------------------------------------------

static void *tx_worker(void *arg) {
    struct ob_runtime *rt = (struct ob_runtime *)arg;
    struct ob_game snapshot;
    uint64_t tick_id = 0;
    char json[OB_OBST_MAX_BYTES];

    while (ob_mailbox_take(&rt->mailbox, &snapshot, &tick_id)) {
        size_t len = 0;
        if (!ob_serialize_obst(&snapshot, tick_id, json, sizeof(json), &len)) {
            fprintf(stderr, "OBST serialization overflow at tick %llu\n",
                    (unsigned long long)tick_id);
            continue;
        }
        (void)ob_udp_send_obst(rt->output_fd, &rt->display_addr, json, len);
    }
    return NULL;
}

// ---------------------------------------------------------------------------
// Thread Affinity
// ---------------------------------------------------------------------------

static bool pin_thread(pthread_t thread, int cpu, const char *role) {
    if (cpu < 0 || cpu >= CPU_SETSIZE) {
        fprintf(stderr, "Invalid CPU %d for %s thread\n", cpu, role);
        return false;
    }

    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(cpu, &set);

    int rc = pthread_setaffinity_np(thread, sizeof(set), &set);
    if (rc != 0) {
        fprintf(stderr, "Failed to pin %s thread to CPU %d: %s\n", role, cpu, strerror(rc));
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Runtime Lifecycle
// ---------------------------------------------------------------------------

static bool runtime_init(struct ob_runtime *rt, const struct ob_config *cfg) {
    memset(rt, 0, sizeof(*rt));
    rt->cfg = cfg;
    rt->input_fd = -1;
    rt->output_fd = -1;
    rt->timer_fd = -1;

    if (!install_signal_handlers()) {
        return false;
    }

    rt->input_fd = ob_udp_open_input(cfg->input_port);
    if (rt->input_fd < 0) {
        return false;
    }

    rt->output_fd = ob_udp_open_output(cfg->display_host, cfg->display_port, &rt->display_addr);
    if (rt->output_fd < 0) {
        return false;
    }

    uint64_t now_ns = 0;
    if (!read_monotonic_ns(&now_ns)) {
        return false;
    }
    rt->timer_fd = open_step_timer(now_ns + OB_STEP_NS);
    if (rt->timer_fd < 0) {
        return false;
    }

    if (!ob_mailbox_init(&rt->mailbox)) {
        fprintf(stderr, "Failed to initialize state mailbox\n");
        return false;
    }
    rt->mailbox_ready = true;

    if (cfg->pin_cpus && !pin_thread(pthread_self(), cfg->game_cpu, "game")) {
        return false;
    }

    int rc = pthread_create(&rt->tx_thread, NULL, tx_worker, rt);
    if (rc != 0) {
        fprintf(stderr, "pthread_create: %s\n", strerror(rc));
        return false;
    }
    rt->tx_started = true;

    (void)pthread_setname_np(rt->tx_thread, "tx");
    if (cfg->pin_cpus && !pin_thread(rt->tx_thread, cfg->tx_cpu, "tx")) {
        return false;
    }
    return true;
}

static void runtime_cleanup(struct ob_runtime *rt) {
    if (rt->mailbox_ready) {
        ob_mailbox_close(&rt->mailbox);
    }
    if (rt->tx_started) {
        (void)pthread_join(rt->tx_thread, NULL);
        rt->tx_started = false;
    }
    if (rt->mailbox_ready) {
        ob_mailbox_destroy(&rt->mailbox);
        rt->mailbox_ready = false;
    }
    if (rt->timer_fd >= 0) {
        close(rt->timer_fd);
        rt->timer_fd = -1;
    }
    if (rt->input_fd >= 0) {
        close(rt->input_fd);
        rt->input_fd = -1;
    }
    if (rt->output_fd >= 0) {
        close(rt->output_fd);
        rt->output_fd = -1;
    }
}

// ---------------------------------------------------------------------------
// Main Loop
// ---------------------------------------------------------------------------

static bool advance_ticks(struct ob_runtime *rt, struct ob_game *game,
                          struct ob_input_state *inputs, uint64_t *tick_id, uint64_t expirations) {
    uint64_t now_ns = 0;
    if (!read_monotonic_ns(&now_ns)) {
        return false;
    }
    ob_input_expire_stale(inputs, rt->cfg->players, now_ns / OB_NS_PER_MS, OB_INPUT_WATCHDOG_MS);

    bool clamped = expirations > OB_MAX_CATCHUP_TICKS;
    (void)ob_runtime_step_ticks(game, inputs, tick_id, expirations);

    if (clamped && !resync_step_timer(rt->timer_fd)) {
        return false;
    }
    return ob_mailbox_publish(&rt->mailbox, game, *tick_id);
}

static bool run_game_loop(struct ob_runtime *rt) {
    struct ob_game game;
    struct ob_input_state inputs;
    uint64_t tick_id = 0;

    ob_game_init(&game, rt->cfg->players);
    ob_input_init(&inputs);

    struct pollfd fds[OB_POLL_COUNT] = {
        [OB_POLL_INPUT] = {.fd = rt->input_fd, .events = POLLIN},
        [OB_POLL_TIMER] = {.fd = rt->timer_fd, .events = POLLIN},
    };

    while (!g_stop_requested) {
        int ready = poll(fds, OB_POLL_COUNT, -1);
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("poll");
            return false;
        }
        if (((fds[OB_POLL_INPUT].revents | fds[OB_POLL_TIMER].revents) &
             (POLLERR | POLLHUP | POLLNVAL)) != 0) {
            fprintf(stderr, "poll fd error\n");
            return false;
        }

        if ((fds[OB_POLL_INPUT].revents & POLLIN) != 0) {
            uint64_t now_ns = 0;
            if (!read_monotonic_ns(&now_ns)) {
                return false;
            }
            if (!ob_udp_drain_inputs(rt->input_fd, rt->cfg->players, &inputs,
                                     now_ns / OB_NS_PER_MS)) {
                return false;
            }
        }
        if ((fds[OB_POLL_TIMER].revents & POLLIN) != 0) {
            uint64_t expirations = 0;
            if (!drain_timer(rt->timer_fd, &expirations)) {
                return false;
            }
            if (expirations == 0) {
                continue;
            }
            if (!advance_ticks(rt, &game, &inputs, &tick_id, expirations)) {
                return false;
            }
        }
    }
    return true;
}

static void dispatch_tick_actions(struct ob_game *game, struct ob_input_state *inputs) {
    if (game->game_over) {
        ob_input_clear_actions(inputs);
        return;
    }

    int actors[OB_MAX_PLAYERS];
    size_t action_count = ob_input_pop_tick_actions(inputs, actors, OB_MAX_PLAYERS);
    for (size_t i = 0; i < action_count; ++i) {
        ob_game_apply_action(game, actors[i]);
    }
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

uint64_t ob_runtime_step_ticks(struct ob_game *game, struct ob_input_state *inputs,
                               uint64_t *tick_id, uint64_t expirations) {
    uint64_t steps = expirations > OB_MAX_CATCHUP_TICKS ? OB_MAX_CATCHUP_TICKS : expirations;
    uint64_t executed = 0;

    for (uint64_t step = 0; step < steps; ++step) {
        ob_input_sync_to_game(inputs, game);
        dispatch_tick_actions(game, inputs);

        bool restarted = ob_game_step(game, OB_STEP_MS);
        (*tick_id)++;
        executed++;

        if (restarted) {
            ob_input_reset_round(inputs);
            break;
        }
    }

    return executed;
}

int ob_runtime_run(const struct ob_config *cfg) {
    struct ob_runtime rt;
    g_stop_requested = 0;

    if (!runtime_init(&rt, cfg)) {
        runtime_cleanup(&rt);
        return 1;
    }

    bool ok = run_game_loop(&rt);
    runtime_cleanup(&rt);
    return ok ? 0 : 1;
}
