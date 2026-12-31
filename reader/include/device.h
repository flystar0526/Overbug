#ifndef OVERBUG_READER_DEVICE_H
#define OVERBUG_READER_DEVICE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// ---------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------

#define OB_READER_DEFAULT_DEV "/dev/overbug_buttons"
#define OB_READER_OBTN_LINE_LEN 8U

// ---------------------------------------------------------------------------
// Device Operations
// ---------------------------------------------------------------------------

/*
 * Open the keypad character device in non-blocking mode with O_ASYNC SIGIO
 * notifications delivered to the current process. Returns fd or -1 on error.
 */
int ob_reader_dev_open(const char *path);

/* Close the keypad device descriptor if valid (fd >= 0). */
void ob_reader_dev_close(int fd);

/*
 * Parse a single "OBTN XX\n" line into a 6-bit button bitmask clamped to
 * OB_BTN_VALID_MASK. Leaves out_mask untouched and returns false on error.
 */
bool ob_reader_dev_parse_line(const char *buf, size_t len, uint8_t *out_mask);

#endif /* OVERBUG_READER_DEVICE_H */
