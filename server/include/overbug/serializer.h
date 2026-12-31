#ifndef OVERBUG_SERVER_SERIALIZER_H
#define OVERBUG_SERVER_SERIALIZER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "overbug/types.h"

/*
 * Serializes a complete self-describing OBST JSON snapshot in a single pass.
 * Returns true on success and writes the byte length (excluding NUL) to *out_len.
 * Returns false if the buffer is NULL, too small, or formatting fails.
 */
bool ob_serialize_obst(const struct ob_game *game, uint64_t tick_id, char *buf, size_t cap,
                       size_t *out_len);

#endif /* OVERBUG_SERVER_SERIALIZER_H */
