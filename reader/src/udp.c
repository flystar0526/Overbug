#include "udp.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "overbug/buttons.h"
#include "overbug/protocol.h"

// ---------------------------------------------------------------------------
// UDP Input Forwarding
// ---------------------------------------------------------------------------

int ob_reader_udp_open(const char *host, int port) {
    if (host == NULL || port < 1 || port > 65535) {
        return -1;
    }

    struct sockaddr_in dst;
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_port = htons((uint16_t)port);

    if (inet_pton(AF_INET, host, &dst.sin_addr) != 1) {
        fprintf(stderr, "invalid server address: %s\n", host);
        return -1;
    }

    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0) {
        perror("socket");
        return -1;
    }

    if (connect(sock, (const struct sockaddr *)&dst, sizeof(dst)) < 0) {
        perror("connect");
        close(sock);
        return -1;
    }

    return sock;
}

void ob_reader_udp_close(int sock) {
    if (sock >= 0) {
        close(sock);
    }
}

bool ob_reader_udp_send_obin(int sock, uint8_t player_id, uint8_t button_mask) {
    if (sock < 0 || player_id < 1U || player_id > (uint8_t)OB_MAX_PLAYERS) {
        return false;
    }

    struct ob_obin_packet pkt;
    memcpy(pkt.magic, OB_OBIN_MAGIC, OB_OBIN_MAGIC_LEN);
    pkt.player_id = player_id;
    pkt.button_mask = (uint8_t)(button_mask & OB_BTN_VALID_MASK);

    ssize_t sent;
    do {
        sent = send(sock, &pkt, sizeof(pkt), 0);
    } while (sent < 0 && errno == EINTR);

    if (sent < 0) {
        perror("send");
        return false;
    }

    return (size_t)sent == sizeof(pkt);
}
