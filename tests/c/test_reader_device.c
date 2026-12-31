#include <stdint.h>

#include "device.h"
#include "overbug/buttons.h"
#include "test_runner.h"

// ---------------------------------------------------------------------------
// Valid Hex Mask Tests
// ---------------------------------------------------------------------------

static void test_parse_valid_zero_and_all_buttons(void) {
    uint8_t mask = 0xFFU;

    OB_ASSERT(ob_reader_dev_parse_line("OBTN 00\n", 8U, &mask));
    OB_ASSERT_EQ_INT(0x00, mask);

    OB_ASSERT(ob_reader_dev_parse_line("OBTN 3F\n", 8U, &mask));
    OB_ASSERT_EQ_INT(OB_BTN_VALID_MASK, mask);
}

static void test_parse_valid_upper_and_lowercase_hex(void) {
    uint8_t mask = 0U;

    OB_ASSERT(ob_reader_dev_parse_line("OBTN 15\n", 8U, &mask));
    OB_ASSERT_EQ_INT(OB_BTN_UP | OB_BTN_LEFT | OB_BTN_ACTION, mask);

    OB_ASSERT(ob_reader_dev_parse_line("OBTN 2a\n", 8U, &mask));
    OB_ASSERT_EQ_INT(OB_BTN_DOWN | OB_BTN_RIGHT | OB_BTN_SOLDER, mask);

    OB_ASSERT(ob_reader_dev_parse_line("OBTN 30\n", 8U, &mask));
    OB_ASSERT_EQ_INT(OB_BTN_RESTART_MASK, mask);
}

// ---------------------------------------------------------------------------
// Bitmask Clamping Tests
// ---------------------------------------------------------------------------

static void test_parse_clamps_high_bits_to_6bit_mask(void) {
    uint8_t mask = 0U;

    OB_ASSERT(ob_reader_dev_parse_line("OBTN FF\n", 8U, &mask));
    OB_ASSERT_EQ_INT(0x3F, mask);

    OB_ASSERT(ob_reader_dev_parse_line("OBTN C5\n", 8U, &mask));
    OB_ASSERT_EQ_INT(OB_BTN_UP | OB_BTN_LEFT, mask);

    OB_ASSERT(ob_reader_dev_parse_line("OBTN 40\n", 8U, &mask));
    OB_ASSERT_EQ_INT(0x00, mask);

    OB_ASSERT(ob_reader_dev_parse_line("OBTN 80\n", 8U, &mask));
    OB_ASSERT_EQ_INT(0x00, mask);
}

// ---------------------------------------------------------------------------
// Malformed & Truncated Input Tests
// ---------------------------------------------------------------------------

static void test_parse_rejects_truncated_and_oversized_lines(void) {
    uint8_t mask = 0x2AU;

    OB_ASSERT(!ob_reader_dev_parse_line("", 0U, &mask));
    OB_ASSERT_EQ_INT(0x2A, mask);

    OB_ASSERT(!ob_reader_dev_parse_line("OBTN 1\n", 7U, &mask));
    OB_ASSERT_EQ_INT(0x2A, mask);

    OB_ASSERT(!ob_reader_dev_parse_line("OBTN 01", 7U, &mask));
    OB_ASSERT_EQ_INT(0x2A, mask);

    OB_ASSERT(!ob_reader_dev_parse_line("OBTN 01\n\n", 9U, &mask));
    OB_ASSERT_EQ_INT(0x2A, mask);

    OB_ASSERT(!ob_reader_dev_parse_line("OBTN 01 \n", 9U, &mask));
    OB_ASSERT_EQ_INT(0x2A, mask);
}

static void test_parse_rejects_bad_prefix_newline_and_hex(void) {
    uint8_t mask = 0x15U;

    OB_ASSERT(!ob_reader_dev_parse_line("OBIN 01\n", 8U, &mask));
    OB_ASSERT(!ob_reader_dev_parse_line("obtn 01\n", 8U, &mask));
    OB_ASSERT(!ob_reader_dev_parse_line("OBTN_01\n", 8U, &mask));
    OB_ASSERT(!ob_reader_dev_parse_line("OBTN 01\r", 8U, &mask));
    OB_ASSERT(!ob_reader_dev_parse_line("OBTN 01 ", 8U, &mask));
    OB_ASSERT(!ob_reader_dev_parse_line("OBTN 0G\n", 8U, &mask));
    OB_ASSERT(!ob_reader_dev_parse_line("OBTN g0\n", 8U, &mask));
    OB_ASSERT(!ob_reader_dev_parse_line("OBTN -1\n", 8U, &mask));
    OB_ASSERT(!ob_reader_dev_parse_line("OBTN  1\n", 8U, &mask));
    OB_ASSERT(!ob_reader_dev_parse_line("OBTN 1 \n", 8U, &mask));
    OB_ASSERT_EQ_INT(0x15, mask);
}

static void test_parse_rejects_null_arguments(void) {
    uint8_t mask = 0x07U;

    OB_ASSERT(!ob_reader_dev_parse_line(NULL, 8U, &mask));
    OB_ASSERT_EQ_INT(0x07, mask);

    OB_ASSERT(!ob_reader_dev_parse_line("OBTN 01\n", 8U, NULL));
}

// ---------------------------------------------------------------------------
// Test Suite Entrypoint
// ---------------------------------------------------------------------------

void ob_run_reader_device_tests(void) {
    OB_RUN_TEST(test_parse_valid_zero_and_all_buttons);
    OB_RUN_TEST(test_parse_valid_upper_and_lowercase_hex);
    OB_RUN_TEST(test_parse_clamps_high_bits_to_6bit_mask);
    OB_RUN_TEST(test_parse_rejects_truncated_and_oversized_lines);
    OB_RUN_TEST(test_parse_rejects_bad_prefix_newline_and_hex);
    OB_RUN_TEST(test_parse_rejects_null_arguments);
}
