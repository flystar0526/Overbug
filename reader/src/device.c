#include "device.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "overbug/buttons.h"

// ---------------------------------------------------------------------------
// Internal Helpers
// ---------------------------------------------------------------------------

static int hex_nibble(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

// ---------------------------------------------------------------------------
// Device Operations
// ---------------------------------------------------------------------------

int ob_reader_dev_open(const char *path) {
    if (path == NULL || path[0] == '\0') {
        return -1;
    }

    int fd = open(path, O_RDONLY | O_NONBLOCK);
    if (fd < 0) {
        perror(path);
        return -1;
    }

    if (fcntl(fd, F_SETOWN, getpid()) < 0) {
        perror("fcntl F_SETOWN");
        close(fd);
        return -1;
    }

    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_ASYNC) < 0) {
        perror("fcntl");
        close(fd);
        return -1;
    }

    return fd;
}

void ob_reader_dev_close(int fd) {
    if (fd >= 0) {
        close(fd);
    }
}

bool ob_reader_dev_parse_line(const char *buf, size_t len, uint8_t *out_mask) {
    if (buf == NULL || out_mask == NULL) {
        return false;
    }
    if (len != OB_READER_OBTN_LINE_LEN) {
        return false;
    }
    if (memcmp(buf, "OBTN ", 5U) != 0 || buf[7] != '\n') {
        return false;
    }

    int hi = hex_nibble(buf[5]);
    int lo = hex_nibble(buf[6]);
    if (hi < 0 || lo < 0) {
        return false;
    }

    *out_mask = (uint8_t)((((unsigned int)hi << 4U) | (unsigned int)lo) & OB_BTN_VALID_MASK);
    return true;
}
