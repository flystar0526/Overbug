#ifndef OVERBUG_BUTTONS_H
#define OVERBUG_BUTTONS_H

/*
 * Canonical 6-bit controller button bitmask shared across the kernel driver,
 * userspace hardware reader, game server, and Python clients.
 */
#define OB_BTN_UP 0x01U
#define OB_BTN_DOWN 0x02U
#define OB_BTN_LEFT 0x04U
#define OB_BTN_RIGHT 0x08U
#define OB_BTN_ACTION 0x10U
#define OB_BTN_SOLDER 0x20U

#define OB_BTN_VALID_MASK 0x3FU
#define OB_BTN_RESTART_MASK (OB_BTN_ACTION | OB_BTN_SOLDER)

#endif /* OVERBUG_BUTTONS_H */
