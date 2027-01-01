#ifndef OVERBUG_TEST_RUNNER_H
#define OVERBUG_TEST_RUNNER_H

#include <math.h>
#include <stdio.h>
#include <string.h>

// ---------------------------------------------------------------------------
// Shared Test Counters
// ---------------------------------------------------------------------------

extern int ob_test_failures;
extern int ob_test_count;

// ---------------------------------------------------------------------------
// Assertion Macros
// ---------------------------------------------------------------------------

#define OB_ASSERT(cond)                                                                            \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                      \
            ob_test_failures++;                                                                    \
            return;                                                                                \
        }                                                                                          \
    } while (0)

#define OB_ASSERT_EQ_INT(expected, actual)                                                         \
    do {                                                                                           \
        long long _exp = (long long)(expected);                                                    \
        long long _act = (long long)(actual);                                                      \
        if (_exp != _act) {                                                                        \
            fprintf(stderr, "  FAIL %s:%d: expected %lld, got %lld (%s)\n", __FILE__, __LINE__,    \
                    _exp, _act, #actual);                                                          \
            ob_test_failures++;                                                                    \
            return;                                                                                \
        }                                                                                          \
    } while (0)

#define OB_ASSERT_EQ_STR(expected, actual)                                                         \
    do {                                                                                           \
        const char *_exp = (expected);                                                             \
        const char *_act = (actual);                                                               \
        if (_act == NULL || strcmp(_exp, _act) != 0) {                                             \
            fprintf(stderr, "  FAIL %s:%d: expected \"%s\", got \"%s\"\n", __FILE__, __LINE__,     \
                    _exp, _act ? _act : "(null)");                                                 \
            ob_test_failures++;                                                                    \
            return;                                                                                \
        }                                                                                          \
    } while (0)

#define OB_ASSERT_NEAR(expected, actual, tol)                                                      \
    do {                                                                                           \
        double _exp = (double)(expected);                                                          \
        double _act = (double)(actual);                                                            \
        if (fabs(_exp - _act) > (double)(tol)) {                                                   \
            fprintf(stderr, "  FAIL %s:%d: expected %.4f +/- %.4f, got %.4f\n", __FILE__,          \
                    __LINE__, _exp, (double)(tol), _act);                                          \
            ob_test_failures++;                                                                    \
            return;                                                                                \
        }                                                                                          \
    } while (0)

// ---------------------------------------------------------------------------
// Test Execution Macro
// ---------------------------------------------------------------------------

#define OB_RUN_TEST(fn)                                                                            \
    do {                                                                                           \
        int _before = ob_test_failures;                                                            \
        ob_test_count++;                                                                           \
        fn();                                                                                      \
        if (ob_test_failures == _before) {                                                         \
            printf("  PASS %s\n", #fn);                                                            \
        }                                                                                          \
    } while (0)

// ---------------------------------------------------------------------------
// Test Suite Entrypoints
// ---------------------------------------------------------------------------

void ob_run_config_tests(void);
void ob_run_world_tests(void);
void ob_run_order_tests(void);
void ob_run_station_tests(void);
void ob_run_dash_tests(void);
void ob_run_round_tests(void);
void ob_run_input_tests(void);
void ob_run_serializer_tests(void);
void ob_run_mailbox_tests(void);
void ob_run_reader_device_tests(void);

#endif /* OVERBUG_TEST_RUNNER_H */
