#include "kb_input_adapter.h"

#include <stdio.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #expr); \
    return 1; } } while (0)

static int mapping_contract(void) {
    kb_input_adapter input;
    kb_input_adapter_init(&input);
    CHECK(input.actions.axis_dead_zone == KB_INPUT_DEAD_ZONE);
    CHECK(input.actions.repeat_delay_ms == KB_INPUT_REPEAT_DELAY_MS);
    CHECK(input.actions.repeat_interval_ms == KB_INPUT_REPEAT_INTERVAL_MS);
    for (unsigned action = 0; action < (unsigned)KB_ACTION_COUNT; ++action) {
        if (action == (unsigned)KB_ACTION_QUIT || action == (unsigned)KB_ACTION_CONFIRM ||
            action == (unsigned)KB_ACTION_SETTINGS ||
            action == (unsigned)KB_ACTION_AIM_GUIDE ||
            action == (unsigned)KB_ACTION_REDUCED_MOTION ||
            action == (unsigned)KB_ACTION_RERACK ||
            action == (unsigned)KB_ACTION_ELEVATION_UP ||
            action == (unsigned)KB_ACTION_ELEVATION_DOWN) continue;
        CHECK(kittyin_action_map_has_binding(&input.actions, (uint16_t)action,
                                              KITTYIN_DEVICE_GAMEPAD));
    }
    kb_input_adapter_close(&input);
    return 0;
}

static int keyboard_gamepad_parity(void) {
    kb_input_adapter input;
    kittyin_action_event out[8];
    kittykb_event key = {0};
    kittyin_gamepad_event pad = {0};
    size_t n;
    kb_input_adapter_init(&input);

    key.key = 'a'; key.action = KITTYKB_ACTION_PRESS;
    n = kb_input_adapter_key(&input, &key, out, 8u);
    CHECK(n == 1u && out[0].action == KB_ACTION_AIM_LEFT &&
          out[0].phase == KITTYIN_ACTION_PRESS && out[0].device == KITTYIN_DEVICE_KEYBOARD);
    key.action = KITTYKB_ACTION_RELEASE;
    CHECK(kb_input_adapter_key(&input, &key, out, 8u) == 1u);

    pad.kind = KITTYIN_GAMEPAD_CONNECTED; pad.gamepad = 0u;
    (void)kb_input_adapter_gamepad(&input, &pad, out, 8u);
    pad.kind = KITTYIN_GAMEPAD_AXIS; pad.control = 0u; pad.value = -7999;
    CHECK(kb_input_adapter_gamepad(&input, &pad, out, 8u) == 0u);
    pad.value = -16000;
    n = kb_input_adapter_gamepad(&input, &pad, out, 8u);
    CHECK(n == 1u && out[0].action == KB_ACTION_AIM_LEFT &&
          out[0].phase == KITTYIN_ACTION_PRESS && out[0].device == KITTYIN_DEVICE_GAMEPAD);
    CHECK(kb_input_adapter_advance(&input, KB_INPUT_REPEAT_DELAY_MS - 1u, out, 8u) == 0u);
    n = kb_input_adapter_advance(&input, 1u, out, 8u);
    CHECK(n == 1u && out[0].action == KB_ACTION_AIM_LEFT && out[0].phase == KITTYIN_ACTION_REPEAT);
    pad.kind = KITTYIN_GAMEPAD_DISCONNECTED;
    n = kb_input_adapter_gamepad(&input, &pad, out, 8u);
    CHECK(n >= 1u && out[0].action == KB_ACTION_AIM_LEFT && out[0].phase == KITTYIN_ACTION_RELEASE);
    kb_input_adapter_close(&input);
    return 0;
}

static int buttons_and_release(void) {
    kb_input_adapter input;
    kittyin_gamepad_event pad = {KITTYIN_GAMEPAD_CONNECTED, 0u, 0u, 0, false};
    kittyin_action_event out[8];
    size_t n;
    kb_input_adapter_init(&input);
    (void)kb_input_adapter_gamepad(&input, &pad, out, 8u);
    pad.kind = KITTYIN_GAMEPAD_BUTTON; pad.control = 0u; pad.value = 1;
    n = kb_input_adapter_gamepad(&input, &pad, out, 8u);
    CHECK(n == 1u && out[0].action == KB_ACTION_POWER && out[0].phase == KITTYIN_ACTION_PRESS);
    n = kb_input_adapter_release_all(&input, out, 8u);
    CHECK(n == 1u && out[0].action == KB_ACTION_POWER && out[0].phase == KITTYIN_ACTION_RELEASE);
    CHECK(kb_input_action_key(KB_ACTION_POWER) == ' ');
    CHECK(kb_input_action_key(KB_ACTION_QUIT) == 27u);
    kb_input_adapter_close(&input);
    return 0;
}

int main(void) {
    CHECK(mapping_contract() == 0);
    CHECK(keyboard_gamepad_parity() == 0);
    CHECK(buttons_and_release() == 0);
    {
        double x = 0, y = 0;
        CHECK(kb_input_local_coordinates(125, 80, 25, 30, 640, 400, &x, &y) && x == 100 && y == 50);
        CHECK(kb_input_local_coordinates(5, 999, 25, 30, 640, 400, &x, &y) && x == 0 && y == 399);
        CHECK(!kb_input_local_coordinates(5, 5, 0, 0, 0, 400, &x, &y));
    }
    puts("input adapter tests passed");
    return 0;
}
