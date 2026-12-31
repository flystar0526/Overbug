#ifndef OVERBUG_PROTOCOL_H
#define OVERBUG_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

#include "overbug/buttons.h"

// ---------------------------------------------------------------------------
// Protocol Constants
// ---------------------------------------------------------------------------

#define OB_OBIN_MAGIC "OBIN"
#define OB_OBIN_MAGIC_LEN 4U
#define OB_OBIN_PACKET_SIZE 6U

#define OB_MAX_PLAYERS 4

#define OB_DEFAULT_INPUT_PORT 17666
#define OB_DEFAULT_DISPLAY_PORT 17667
#define OB_DEFAULT_DISPLAY_HOST "127.0.0.1"

#define OB_OBST_MAX_BYTES 32768U

// ---------------------------------------------------------------------------
// Packet Definitions
// ---------------------------------------------------------------------------

/*
 * Fixed 6-byte binary UDP input packet sent from controllers to the server.
 */
struct __attribute__((packed)) ob_obin_packet {
    char magic[4];       /* "OBIN" */
    uint8_t player_id;   /* 1..OB_MAX_PLAYERS */
    uint8_t button_mask; /* Lower 6 bits: OB_BTN_* */
};

_Static_assert(sizeof(struct ob_obin_packet) == OB_OBIN_PACKET_SIZE,
               "ob_obin_packet must be exactly 6 bytes");

#endif /* OVERBUG_PROTOCOL_H */
