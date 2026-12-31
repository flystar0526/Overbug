#ifndef OVERBUG_SERVER_UDP_H
#define OVERBUG_SERVER_UDP_H

#include <netinet/in.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "overbug/input.h"

// ---------------------------------------------------------------------------
// Socket Setup
// ---------------------------------------------------------------------------

int ob_udp_open_input(int port);
int ob_udp_open_output(const char *host, int port, struct sockaddr_in *out_addr);

// ---------------------------------------------------------------------------
// Packet I/O
// ---------------------------------------------------------------------------

bool ob_udp_decode_obin(const uint8_t *buf, size_t len, int players_count, uint8_t *out_player_id,
                        uint8_t *out_button_mask);
bool ob_udp_drain_inputs(int fd, int players_count, struct ob_input_state *in);
bool ob_udp_send_obst(int fd, const struct sockaddr_in *dest, const char *payload, size_t len);

#endif /* OVERBUG_SERVER_UDP_H */
