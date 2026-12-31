#include "overbug/udp.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "overbug/protocol.h"

// ---------------------------------------------------------------------------
// Socket Setup
// ---------------------------------------------------------------------------

int ob_udp_open_input(int port) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        perror("socket");
        return -1;
    }

    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        perror("fcntl");
        close(fd);
        return -1;
    }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)port);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);

    if (bind(fd, (const struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind input port");
        close(fd);
        return -1;
    }
    return fd;
}

int ob_udp_open_output(const char *host, int port, struct sockaddr_in *out_addr) {
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)port);

    if (inet_pton(AF_INET, host, &addr.sin_addr) != 1) {
        fprintf(stderr, "Invalid IPv4 address for --display-host: %s\n", host);
        return -1;
    }

    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        perror("socket");
        return -1;
    }

    *out_addr = addr;
    return fd;
}

// ---------------------------------------------------------------------------
// OBIN Input Decoding & Reception
// ---------------------------------------------------------------------------

bool ob_udp_decode_obin(const uint8_t *buf, size_t len, int players_count, uint8_t *out_player_id,
                        uint8_t *out_button_mask) {
    if (buf == NULL || len != sizeof(struct ob_obin_packet)) {
        return false;
    }

    struct ob_obin_packet packet;
    memcpy(&packet, buf, sizeof(packet));

    if (memcmp(packet.magic, OB_OBIN_MAGIC, OB_OBIN_MAGIC_LEN) != 0) {
        return false;
    }
    if (packet.player_id < 1U || packet.player_id > (uint8_t)players_count ||
        packet.player_id > (uint8_t)OB_MAX_PLAYERS) {
        return false;
    }
    if ((packet.button_mask & (uint8_t)(~OB_BTN_VALID_MASK)) != 0U) {
        return false;
    }

    *out_player_id = packet.player_id;
    *out_button_mask = packet.button_mask;
    return true;
}

bool ob_udp_drain_inputs(int fd, int players_count, struct ob_input_state *in, uint64_t now_ms) {
    for (;;) {
        uint8_t packet[8];
        ssize_t len = recv(fd, packet, sizeof(packet), 0);
        if (len < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
                return true;
            }
            perror("recv");
            return false;
        }

        uint8_t player_id = 0;
        uint8_t button_mask = 0;
        if (!ob_udp_decode_obin(packet, (size_t)len, players_count, &player_id, &button_mask)) {
            continue;
        }
        ob_input_apply_packet(in, players_count, player_id, button_mask, now_ms);
    }
}

// ---------------------------------------------------------------------------
// OBST State Transmission
// ---------------------------------------------------------------------------

bool ob_udp_send_obst(int fd, const struct sockaddr_in *dest, const char *payload, size_t len) {
    ssize_t sent = sendto(fd, payload, len, 0, (const struct sockaddr *)dest, sizeof(*dest));
    if (sent < 0) {
        if (errno == EINTR) {
            return true;
        }
        perror("sendto");
        return false;
    }
    return (size_t)sent == len;
}
