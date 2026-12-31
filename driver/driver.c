// SPDX-License-Identifier: GPL-2.0
/*
 * Overbug 2x3 keypad driver (/dev/overbug_buttons).
 * Supports active polling and interrupt-driven idle mode with SIGIO wakeup.
 */
#include <linux/delay.h>
#include <linux/fs.h>
#include <linux/gpio.h>
#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/jiffies.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/spinlock.h>
#include <linux/uaccess.h>
#include <linux/wait.h>
#include <overbug/buttons.h>

// ---------------------------------------------------------------------------
// Constants, Parameters & State
// ---------------------------------------------------------------------------

#define NROWS 2
#define NCOLS 3
#define NPINS (NROWS + NCOLS)
#define LINE_LEN 8 /* "OBTN XX\n" */

enum ob_mode {
    OB_POLL = 0,
    OB_ARMED,
};

/* Module parameters */
static int rows[NROWS] = {4, 17};
static int cols[NCOLS] = {5, 6, 13};
static int idle_ms = 5000;

module_param_array(rows, int, NULL, 0444);
MODULE_PARM_DESC(rows, "BCM GPIOs for R1,R2");
module_param_array(cols, int, NULL, 0444);
MODULE_PARM_DESC(cols, "BCM GPIOs for C1,C2,C3");
module_param(idle_ms, int, 0444);
MODULE_PARM_DESC(idle_ms, "Idle duration in ms before entering ARMED mode");

/* Keypad matrix to button bitmask mapping */
static const u8 keymap[NROWS][NCOLS] = {
    {OB_BTN_LEFT, OB_BTN_UP, OB_BTN_RIGHT},
    {OB_BTN_ACTION, OB_BTN_DOWN, OB_BTN_SOLDER},
};

/* Driver runtime state */
struct ob_dev {
    int col_irq[NCOLS];

    struct mutex scan_lock;
    bool idle;
    unsigned long idle_at;

    spinlock_t mode_lock;
    enum ob_mode mode;

    wait_queue_head_t wq;
    struct fasync_struct *fasync;
};

static struct ob_dev ob;

// ---------------------------------------------------------------------------
// GPIO Helpers
// ---------------------------------------------------------------------------

static int ob_pin(int i) {
    return i < NROWS ? rows[i] : cols[i - NROWS];
}

static void ob_free_pins(int n) {
    while (n--) {
        gpio_free(ob_pin(n));
    }
}

static void ob_rows_input(void) {
    for (int r = 0; r < NROWS; r++) {
        gpio_direction_input(rows[r]);
    }
}

static void ob_rows_low(void) {
    for (int r = 0; r < NROWS; r++) {
        gpio_direction_output(rows[r], 0);
    }

    udelay(10);
}

static bool ob_any_key_down(void) {
    for (int c = 0; c < NCOLS; c++) {
        if (gpio_get_value(cols[c]) == 0) {
            return true;
        }
    }

    return false;
}

/* Scan the 2x3 keypad and return the pressed button bitmask. */
static u8 ob_scan(void) {
    u8 mask = 0;

    for (int r = 0; r < NROWS; r++) {
        gpio_direction_output(rows[r], 0);
        udelay(10);

        for (int c = 0; c < NCOLS; c++) {
            if (gpio_get_value(cols[c]) == 0) {
                mask |= keymap[r][c];
            }
        }

        gpio_direction_input(rows[r]);
    }

    return mask;
}

// ---------------------------------------------------------------------------
// Mode & Idle State Machine
// ---------------------------------------------------------------------------

static void ob_idle_reset(void) {
    ob.idle = false;
}

/* Check whether all keys have remained released for idle_ms. */
static bool ob_idle_expired(u8 mask) {
    if (mask != 0) {
        ob_idle_reset();
        return false;
    }

    if (!ob.idle) {
        ob.idle = true;
        ob.idle_at = jiffies;
        return false;
    }

    return time_after_eq(jiffies, ob.idle_at + msecs_to_jiffies(idle_ms));
}

/* Try to enter ARMED mode; abort if a key is currently pressed. */
static bool ob_arm(void) {
    unsigned long flags;
    bool armed = false;

    ob_idle_reset();

    spin_lock_irqsave(&ob.mode_lock, flags);

    ob_rows_low();
    if (ob_any_key_down()) {
        ob_rows_input();
    } else {
        WRITE_ONCE(ob.mode, OB_ARMED);
        for (int c = 0; c < NCOLS; c++) {
            enable_irq(ob.col_irq[c]);
        }
        armed = true;
    }

    spin_unlock_irqrestore(&ob.mode_lock, flags);

    if (armed) {
        pr_info("overbug_buttons: POLLING -> ARMED\n");
    }

    return armed;
}

static void ob_disarm_irqs_locked(void) {
    for (int c = 0; c < NCOLS; c++) {
        disable_irq_nosync(ob.col_irq[c]);
    }
}

/* Wake the driver back to POLLING mode and notify readers. */
static irqreturn_t ob_irq(int irq, void *dev_id) {
    unsigned long flags;
    bool woke = false;

    spin_lock_irqsave(&ob.mode_lock, flags);

    if (ob.mode == OB_ARMED) {
        ob_disarm_irqs_locked();
        ob_rows_input();
        WRITE_ONCE(ob.mode, OB_POLL);
        woke = true;
    }

    spin_unlock_irqrestore(&ob.mode_lock, flags);

    if (woke) {
        pr_info("overbug_buttons: ARMED -> POLLING (irq %d)\n", irq);
        wake_up_interruptible(&ob.wq);
        kill_fasync(&ob.fasync, SIGIO, POLL_IN);
    }

    return IRQ_HANDLED;
}

// ---------------------------------------------------------------------------
// Character Device Operations
// ---------------------------------------------------------------------------

/* Wait until POLLING mode resumes, or return -EAGAIN if non-blocking. */
static int ob_wait_poll(struct file *file) {
    if (READ_ONCE(ob.mode) == OB_POLL) {
        return 0;
    }

    if (file->f_flags & O_NONBLOCK) {
        return -EAGAIN;
    }

    return wait_event_interruptible(ob.wq, READ_ONCE(ob.mode) == OB_POLL);
}

/* Scan with scan_lock held; returns false when the driver is in OB_ARMED. */
static bool ob_try_scan_locked(u8 *out_mask) {
    u8 mask;

    if (READ_ONCE(ob.mode) == OB_ARMED) {
        return false;
    }

    mask = ob_scan();
    if (!ob_idle_expired(mask)) {
        *out_mask = mask;
        return true;
    }

    if (ob_arm()) {
        return false;
    }

    *out_mask = ob_scan();
    return true;
}

static ssize_t ob_read(struct file *file, char __user *buf, size_t len, loff_t *ppos) {
    char line[LINE_LEN + 1];
    u8 mask = 0;
    bool scanned;
    int ret;

    if (len < LINE_LEN) {
        return -EINVAL;
    }

    for (;;) {
        if (mutex_lock_interruptible(&ob.scan_lock)) {
            return -ERESTARTSYS;
        }

        scanned = ob_try_scan_locked(&mask);
        mutex_unlock(&ob.scan_lock);

        if (scanned) {
            break;
        }

        ret = ob_wait_poll(file);
        if (ret) {
            return ret;
        }
    }

    snprintf(line, sizeof(line), "OBTN %02X\n", mask);
    if (copy_to_user(buf, line, LINE_LEN)) {
        return -EFAULT;
    }

    return LINE_LEN;
}

static int ob_fasync(int fd, struct file *filp, int mode) {
    return fasync_helper(fd, filp, mode, &ob.fasync);
}

static int ob_release(struct inode *inode, struct file *filp) {
    ob_fasync(-1, filp, 0);

    mutex_lock(&ob.scan_lock);
    ob_idle_reset();
    mutex_unlock(&ob.scan_lock);

    return 0;
}

static const struct file_operations ob_fops = {
    .owner = THIS_MODULE,
    .read = ob_read,
    .fasync = ob_fasync,
    .release = ob_release,
};

static struct miscdevice ob_misc = {
    .minor = MISC_DYNAMIC_MINOR,
    .name = "overbug_buttons",
    .fops = &ob_fops,
    .mode = 0444,
};

// ---------------------------------------------------------------------------
// Module Lifecycle
// ---------------------------------------------------------------------------

static void ob_free_irqs(int count) {
    while (count--) {
        free_irq(ob.col_irq[count], NULL);
        irq_clear_status_flags(ob.col_irq[count], IRQ_DISABLE_UNLAZY);
    }
}

static int __init ob_init(void) {
    int i = 0;
    int c = 0;
    int ret;

    if (idle_ms < 0) {
        return -EINVAL;
    }

    mutex_init(&ob.scan_lock);
    spin_lock_init(&ob.mode_lock);
    init_waitqueue_head(&ob.wq);
    ob.mode = OB_POLL;
    ob.idle = false;

    for (i = 0; i < NPINS; i++) {
        ret = gpio_request(ob_pin(i), "overbug_buttons");
        if (ret) {
            goto err_pins;
        }

        ret = gpio_direction_input(ob_pin(i));
        if (ret) {
            gpio_free(ob_pin(i));
            goto err_pins;
        }
    }

    for (c = 0; c < NCOLS; c++) {
        ob.col_irq[c] = gpio_to_irq(cols[c]);
        if (ob.col_irq[c] < 0) {
            ret = ob.col_irq[c];
            goto err_irqs;
        }

        irq_set_status_flags(ob.col_irq[c], IRQ_DISABLE_UNLAZY);

        ret = request_irq(ob.col_irq[c], ob_irq, IRQF_TRIGGER_FALLING | IRQF_NO_AUTOEN,
                          "overbug_buttons", NULL);
        if (ret) {
            irq_clear_status_flags(ob.col_irq[c], IRQ_DISABLE_UNLAZY);
            goto err_irqs;
        }
    }

    ret = misc_register(&ob_misc);
    if (ret) {
        goto err_irqs;
    }

    pr_info("overbug_buttons: rows=%d,%d cols=%d,%d,%d idle_ms=%d\n", rows[0], rows[1], cols[0],
            cols[1], cols[2], idle_ms);

    return 0;

err_irqs:
    ob_free_irqs(c);
err_pins:
    pr_err("overbug_buttons: init failed (%d)\n", ret);
    ob_free_pins(i);
    return ret;
}

static void __exit ob_exit(void) {
    unsigned long flags;

    misc_deregister(&ob_misc);

    spin_lock_irqsave(&ob.mode_lock, flags);
    if (ob.mode == OB_ARMED) {
        ob_disarm_irqs_locked();
        WRITE_ONCE(ob.mode, OB_POLL);
    }
    spin_unlock_irqrestore(&ob.mode_lock, flags);

    ob_free_irqs(NCOLS);
    ob_rows_input();
    ob_free_pins(NPINS);
}

module_init(ob_init);
module_exit(ob_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Overbug 2x3 keypad driver with interrupt-driven idle mode");
