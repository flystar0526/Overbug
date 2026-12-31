/*
 * Overbug hardware keypad reader: forwards button states from
 * /dev/overbug_buttons to the game server as 6-byte OBIN UDP packets,
 * sleeping on SIGIO while the kernel driver is in OB_ARMED idle mode.
 */

#include <errno.h>
#include <getopt.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include "device.h"
#include "overbug/protocol.h"
#include "udp.h"

// ---------------------------------------------------------------------------
// Constants & Types
// ---------------------------------------------------------------------------

#define OB_READER_DEFAULT_PLAYER 1
#define OB_READER_DEFAULT_HZ 60
#define OB_READER_MAX_HZ 1000
#define OB_READER_NS_PER_SEC 1000000000L

enum {
    OPT_SERVER = 256,
    OPT_DEV,
    OPT_PORT,
    OPT_PLAYER,
    OPT_HZ,
    OPT_HELP,
};

enum parse_result {
    PARSE_OK = 0,
    PARSE_HELP,
    PARSE_ERROR,
};

struct reader_cfg {
    const char *host;
    const char *dev;
    int port;
    int player;
    int hz;
};

struct sig_masks {
    sigset_t stop;
    sigset_t wait;
};

// ---------------------------------------------------------------------------
// Signal Handling
// ---------------------------------------------------------------------------

static volatile sig_atomic_t g_run = 1;
static volatile sig_atomic_t g_sigio = 0;

static void on_stop(int sig) {
    (void)sig;
    g_run = 0;
}

static void on_sigio(int sig) {
    (void)sig;
    g_sigio = 1;
}

static bool init_signals(struct sig_masks *sigs) {
    struct sigaction sa_stop = {.sa_handler = on_stop};
    struct sigaction sa_io = {.sa_handler = on_sigio};
    sigset_t io;

    sigemptyset(&sa_stop.sa_mask);
    sigemptyset(&sa_io.sa_mask);

    if (sigaction(SIGINT, &sa_stop, NULL) < 0 || sigaction(SIGTERM, &sa_stop, NULL) < 0 ||
        sigaction(SIGIO, &sa_io, NULL) < 0) {
        perror("sigaction");
        return false;
    }

    sigemptyset(&io);
    sigaddset(&io, SIGIO);

    sigemptyset(&sigs->stop);
    sigaddset(&sigs->stop, SIGINT);
    sigaddset(&sigs->stop, SIGTERM);

    if (sigprocmask(SIG_BLOCK, &io, &sigs->wait) < 0) {
        perror("sigprocmask");
        return false;
    }

    sigdelset(&sigs->wait, SIGIO);
    sigdelset(&sigs->wait, SIGINT);
    sigdelset(&sigs->wait, SIGTERM);
    return true;
}

static void drain_sigio(void) {
    sigset_t io;
    struct timespec zero = {0, 0};

    sigemptyset(&io);
    sigaddset(&io, SIGIO);

    while (sigtimedwait(&io, NULL, &zero) > 0) {
    }
}

static bool wait_sigio(const struct sig_masks *sigs) {
    printf("[idle] driver ARMED; sleeping until SIGIO\n");

    sigprocmask(SIG_BLOCK, &sigs->stop, NULL);
    g_sigio = 0;

    while (g_run && !g_sigio) {
        sigsuspend(&sigs->wait);
    }

    sigprocmask(SIG_UNBLOCK, &sigs->stop, NULL);

    if (!g_run) {
        return false;
    }

    printf("[wake] SIGIO received; resuming polling\n");
    return true;
}

// ---------------------------------------------------------------------------
// CLI Parsing
// ---------------------------------------------------------------------------

static void print_usage(FILE *stream, const char *prog) {
    fprintf(stream,
            "Usage: %s --server <PC_IP> [--device %s] "
            "[--port %d] [--player 1..%d] [--hz 1..%d] [--help]\n",
            prog, OB_READER_DEFAULT_DEV, OB_DEFAULT_INPUT_PORT, OB_MAX_PLAYERS, OB_READER_MAX_HZ);
}

static bool parse_int(const char *s, int lo, int hi, int *out) {
    if (s == NULL || s[0] == '\0') {
        return false;
    }

    char *end = NULL;
    errno = 0;
    long val = strtol(s, &end, 10);

    if (errno != 0 || *end != '\0' || val < lo || val > hi) {
        return false;
    }

    *out = (int)val;
    return true;
}

static enum parse_result parse_args(int argc, char *argv[], struct reader_cfg *cfg) {
    static const struct option opts[] = {
        {"server", required_argument, NULL, OPT_SERVER},
        {"device", required_argument, NULL, OPT_DEV},
        {"port", required_argument, NULL, OPT_PORT},
        {"player", required_argument, NULL, OPT_PLAYER},
        {"hz", required_argument, NULL, OPT_HZ},
        {"help", no_argument, NULL, OPT_HELP},
        {NULL, 0, NULL, 0},
    };

    *cfg = (struct reader_cfg){
        .host = NULL,
        .dev = OB_READER_DEFAULT_DEV,
        .port = OB_DEFAULT_INPUT_PORT,
        .player = OB_READER_DEFAULT_PLAYER,
        .hz = OB_READER_DEFAULT_HZ,
    };

    for (int opt; (opt = getopt_long(argc, argv, "", opts, NULL)) != -1;) {
        switch (opt) {
        case OPT_SERVER:
            cfg->host = optarg;
            break;
        case OPT_DEV:
            cfg->dev = optarg;
            break;
        case OPT_PORT:
            if (!parse_int(optarg, 1, 65535, &cfg->port)) {
                return PARSE_ERROR;
            }
            break;
        case OPT_PLAYER:
            if (!parse_int(optarg, 1, OB_MAX_PLAYERS, &cfg->player)) {
                return PARSE_ERROR;
            }
            break;
        case OPT_HZ:
            if (!parse_int(optarg, 1, OB_READER_MAX_HZ, &cfg->hz)) {
                return PARSE_ERROR;
            }
            break;
        case OPT_HELP:
            return PARSE_HELP;
        default:
            return PARSE_ERROR;
        }
    }

    if (cfg->host == NULL || optind != argc) {
        return PARSE_ERROR;
    }
    return PARSE_OK;
}

// ---------------------------------------------------------------------------
// Pacing & Polling Loop
// ---------------------------------------------------------------------------

static void ts_add_ns(struct timespec *ts, long ns) {
    ts->tv_nsec += ns;
    if (ts->tv_nsec >= OB_READER_NS_PER_SEC) {
        ts->tv_sec += ts->tv_nsec / OB_READER_NS_PER_SEC;
        ts->tv_nsec %= OB_READER_NS_PER_SEC;
    }
}

static bool ts_before(const struct timespec *a, const struct timespec *b) {
    return a->tv_sec < b->tv_sec || (a->tv_sec == b->tv_sec && a->tv_nsec < b->tv_nsec);
}

static void pace_sleep(struct timespec *next_ts, long step_ns) {
    struct timespec now;

    ts_add_ns(next_ts, step_ns);
    clock_gettime(CLOCK_MONOTONIC, &now);

    if (ts_before(next_ts, &now)) {
        *next_ts = now;
        ts_add_ns(next_ts, step_ns);
    }

    while (g_run && clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, next_ts, NULL) == EINTR) {
    }
}

static void run_loop(int dev_fd, int sock, const struct reader_cfg *cfg,
                     const struct sig_masks *sigs) {
    long step_ns = OB_READER_NS_PER_SEC / cfg->hz;
    struct timespec next_ts;

    uint8_t prev_mask = 0;
    bool has_prev = false;
    bool need_drain = true;

    clock_gettime(CLOCK_MONOTONIC, &next_ts);

    while (g_run) {
        char buf[16];
        ssize_t n = read(dev_fd, buf, sizeof(buf));

        if (n == 0) {
            break;
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            if (!wait_sigio(sigs)) {
                break;
            }
            clock_gettime(CLOCK_MONOTONIC, &next_ts);
            continue;
        }
        if (n < 0) {
            perror("read");
            break;
        }

        if (need_drain) {
            drain_sigio();
            need_drain = false;
        }

        uint8_t mask = 0;
        if (ob_reader_dev_parse_line(buf, (size_t)n, &mask)) {
            (void)ob_reader_udp_send_obin(sock, (uint8_t)cfg->player, mask);

            if (!has_prev || mask != prev_mask) {
                printf("OBTN %02X\n", mask);
                prev_mask = mask;
                has_prev = true;
            }
        }

        pace_sleep(&next_ts, step_ns);
    }
}

// ---------------------------------------------------------------------------
// Entrypoint
// ---------------------------------------------------------------------------

int main(int argc, char *argv[]) {
    struct reader_cfg cfg;
    struct sig_masks sigs;
    int dev_fd = -1;
    int sock = -1;
    int rc = 1;

    setvbuf(stdout, NULL, _IOLBF, 0);

    enum parse_result parsed = parse_args(argc, argv, &cfg);
    if (parsed == PARSE_HELP) {
        print_usage(stdout, argv[0]);
        return 0;
    }
    if (parsed != PARSE_OK) {
        print_usage(stderr, argv[0]);
        return 1;
    }

    if (!init_signals(&sigs)) {
        return 1;
    }

    dev_fd = ob_reader_dev_open(cfg.dev);
    if (dev_fd < 0) {
        goto cleanup;
    }

    sock = ob_reader_udp_open(cfg.host, cfg.port);
    if (sock < 0) {
        goto cleanup;
    }

    printf("sending %s -> %s:%d as player %d at %d Hz\n", cfg.dev, cfg.host, cfg.port, cfg.player,
           cfg.hz);

    run_loop(dev_fd, sock, &cfg, &sigs);
    rc = 0;

cleanup:
    ob_reader_udp_close(sock);
    ob_reader_dev_close(dev_fd);
    return rc;
}
