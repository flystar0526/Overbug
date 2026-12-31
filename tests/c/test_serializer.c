#include "overbug/game.h"
#include "overbug/serializer.h"
#include "test_runner.h"

// ---------------------------------------------------------------------------
// OBST Serialization Tests
// ---------------------------------------------------------------------------

static void test_serializer_emits_self_describing_obst_with_tick_id(void) {
    struct ob_game game;
    ob_game_init(&game, 2);

    char buf[OB_OBST_MAX_BYTES];
    size_t len = 0;

    OB_ASSERT(ob_serialize_obst(&game, 42U, buf, sizeof(buf), &len));
    OB_ASSERT(len > 0);
    OB_ASSERT_EQ_INT('{', buf[0]);
    OB_ASSERT_EQ_INT('}', buf[len - 1]);
    OB_ASSERT_EQ_INT('\0', buf[len]);

    OB_ASSERT(strstr(buf, "\"packet_id\":\"OBST\"") != NULL);
    OB_ASSERT(strstr(buf, "\"tick_id\":42") != NULL);
    OB_ASSERT(strstr(buf, "\"round_id\":1") != NULL);
    OB_ASSERT(strstr(buf, "\"players_count\":2") != NULL);
    OB_ASSERT(strstr(buf, "\"world\":{\"width\":1280.0,\"height\":720.0") != NULL);
    OB_ASSERT(strstr(buf, "\"type\":\"verifier\"") != NULL);
    OB_ASSERT(strstr(buf, "\"id\":\"verifier_1\"") != NULL);
    OB_ASSERT(strstr(buf, "\"id\":\"bin_resistor\"") != NULL);
    OB_ASSERT(strstr(buf, "\"component\":\"resistor\"") != NULL);
    OB_ASSERT(strstr(buf, "protocol_version") == NULL);
    OB_ASSERT(strstr(buf, "verification_computer") == NULL);
}

static void test_serializer_fails_explicitly_on_small_buffer(void) {
    struct ob_game game;
    ob_game_init(&game, 1);

    char tiny[64];
    size_t len = 999;

    OB_ASSERT(!ob_serialize_obst(&game, 1U, tiny, sizeof(tiny), &len));
    OB_ASSERT_EQ_INT(0, (int)len);
    OB_ASSERT(!ob_serialize_obst(&game, 1U, NULL, 1024U, &len));
    OB_ASSERT(!ob_serialize_obst(&game, 1U, tiny, 0U, &len));
}

// ---------------------------------------------------------------------------
// Test Suite Entrypoint
// ---------------------------------------------------------------------------

void ob_run_serializer_tests(void) {
    OB_RUN_TEST(test_serializer_emits_self_describing_obst_with_tick_id);
    OB_RUN_TEST(test_serializer_fails_explicitly_on_small_buffer);
}
