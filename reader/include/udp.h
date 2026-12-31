#ifndef OVERBUG_READER_UDP_H
#define OVERBUG_READER_UDP_H

#include <stdbool.h>
#include <stdint.h>

// ---------------------------------------------------------------------------
// UDP Input Forwarding
// ---------------------------------------------------------------------------

/*
 * Open a UDP socket connected to the Overbug server at IPv4 host:port.
 * Returns the socket file descriptor or -1 on error.
 */
int ob_reader_udp_open(const char *host, int port);

/* Close the UDP socket descriptor if valid (sock >= 0). */
void ob_reader_udp_close(int sock);

/*
 * Encode and send a 6-byte OBIN packet for player_id (1..OB_MAX_PLAYERS)
 * with button_mask clamped to OB_BTN_VALID_MASK.
 */
bool ob_reader_udp_send_obin(int sock, uint8_t player_id, uint8_t button_mask);

#endif /* OVERBUG_READER_UDP_H */
