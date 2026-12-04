#include "kb_input_adapter.h"

#include <string.h>

static void bind_key(kb_input_adapter *a, kb_action action, uint32_t key) {
    (void)kittyin_action_map_bind_key(&a->actions, (uint16_t)action, key, 0u);
}

static void bind_button(kb_input_adapter *a, kb_action action, uint8_t button) {
    (void)kittyin_action_map_bind_gamepad_button(
        &a->actions, (uint16_t)action, KITTYIN_GAMEPAD_ANY, button);
}

static void bind_axis(kb_input_adapter *a, kb_action action, uint8_t axis,
                      int direction) {
    (void)kittyin_action_map_bind_gamepad_axis(
        &a->actions, (uint16_t)action, KITTYIN_GAMEPAD_ANY, axis, direction);
}

void kb_input_adapter_init(kb_input_adapter *a) {
    if (a == NULL) return;
    memset(a, 0, sizeof(*a));
    kittyin_action_map_init(&a->actions);
    kittyin_gamepads_init(&a->gamepads);
    (void)kittyin_action_map_set_dead_zone(&a->actions, KB_INPUT_DEAD_ZONE);
    (void)kittyin_action_map_set_repeat(&a->actions,
                                        KB_INPUT_REPEAT_DELAY_MS,
                                        KB_INPUT_REPEAT_INTERVAL_MS);

    bind_key(a, KB_ACTION_AIM_LEFT, 'a'); bind_key(a, KB_ACTION_AIM_LEFT, 'A');
    bind_key(a, KB_ACTION_AIM_LEFT, KITTYKB_KEY_LEFT);
    bind_key(a, KB_ACTION_AIM_RIGHT, 'd'); bind_key(a, KB_ACTION_AIM_RIGHT, 'D');
    bind_key(a, KB_ACTION_AIM_RIGHT, KITTYKB_KEY_RIGHT);
    bind_key(a, KB_ACTION_AIM_FINE, 'f'); bind_key(a, KB_ACTION_AIM_FINE, 'F');
    bind_key(a, KB_ACTION_POWER, ' ');
    bind_key(a, KB_ACTION_POWER_UP, KITTYKB_KEY_UP);
    bind_key(a, KB_ACTION_POWER_DOWN, KITTYKB_KEY_DOWN);
    bind_key(a, KB_ACTION_SPIN_LEFT, 'j'); bind_key(a, KB_ACTION_SPIN_RIGHT, 'l');
    bind_key(a, KB_ACTION_SPIN_UP, 'i'); bind_key(a, KB_ACTION_SPIN_DOWN, 'k');
    bind_key(a, KB_ACTION_ELEVATION_UP, 'e'); bind_key(a, KB_ACTION_ELEVATION_DOWN, 'b');
    bind_key(a, KB_ACTION_CAMERA_LEFT, 'c'); bind_key(a, KB_ACTION_CAMERA_RIGHT, 'v');
    bind_key(a, KB_ACTION_CAMERA_UP, 'w'); bind_key(a, KB_ACTION_CAMERA_DOWN, 's');
    bind_key(a, KB_ACTION_OVERHEAD, KITTYKB_KEY_TAB); bind_key(a, KB_ACTION_OVERHEAD, 'o');
    bind_key(a, KB_ACTION_CONFIRM, KITTYKB_KEY_ENTER);
    bind_key(a, KB_ACTION_CANCEL, 27u); bind_key(a, KB_ACTION_QUIT, 27u);
    bind_key(a, KB_ACTION_POCKET_PREVIOUS, '['); bind_key(a, KB_ACTION_POCKET_NEXT, ']');
    bind_key(a, KB_ACTION_PAUSE, 'p'); bind_key(a, KB_ACTION_HELP, 'h');
    bind_key(a, KB_ACTION_SETTINGS, 'z'); bind_key(a, KB_ACTION_AIM_GUIDE, 'g');
    bind_key(a, KB_ACTION_REDUCED_MOTION, 'x'); bind_key(a, KB_ACTION_RERACK, 'r');

    /* Linux joystick convention: A/B/X/Y, shoulders, select/start, sticks. */
    bind_button(a, KB_ACTION_POWER, 0u);       /* A: hold/release shot */
    bind_button(a, KB_ACTION_CANCEL, 1u);      /* B: back */
    bind_button(a, KB_ACTION_SPIN_MODE, 2u);   /* X: spin modifier */
    bind_button(a, KB_ACTION_OVERHEAD, 3u);    /* Y: camera */
    bind_button(a, KB_ACTION_POCKET_PREVIOUS, 4u);
    bind_button(a, KB_ACTION_POCKET_NEXT, 5u);
    bind_button(a, KB_ACTION_HELP, 6u);        /* Select */
    bind_button(a, KB_ACTION_PAUSE, 7u);       /* Start */
    bind_button(a, KB_ACTION_AIM_FINE, 9u);    /* Right stick */
    bind_axis(a, KB_ACTION_AIM_LEFT, 0u, -1);
    bind_axis(a, KB_ACTION_AIM_RIGHT, 0u, 1);
    bind_axis(a, KB_ACTION_POWER_UP, 1u, -1);
    bind_axis(a, KB_ACTION_POWER_DOWN, 1u, 1);
    bind_axis(a, KB_ACTION_CAMERA_LEFT, 2u, -1);
    bind_axis(a, KB_ACTION_CAMERA_RIGHT, 2u, 1);
    bind_axis(a, KB_ACTION_CAMERA_UP, 3u, -1);
    bind_axis(a, KB_ACTION_CAMERA_DOWN, 3u, 1);
    bind_axis(a, KB_ACTION_SPIN_LEFT, 6u, -1);
    bind_axis(a, KB_ACTION_SPIN_RIGHT, 6u, 1);
    bind_axis(a, KB_ACTION_SPIN_UP, 7u, -1);
    bind_axis(a, KB_ACTION_SPIN_DOWN, 7u, 1);
}

size_t kb_input_adapter_key(kb_input_adapter *a, const kittykb_event *key,
                            kittyin_action_event *events, size_t capacity) {
    return a && key ? kittyin_action_map_key(&a->actions, key, events, capacity) : 0u;
}

size_t kb_input_adapter_gamepad(kb_input_adapter *a,
                                const kittyin_gamepad_event *gamepad,
                                kittyin_action_event *events, size_t capacity) {
    return a && gamepad ? kittyin_action_map_gamepad(&a->actions, gamepad, events, capacity) : 0u;
}

size_t kb_input_adapter_advance(kb_input_adapter *a, uint32_t elapsed_ms,
                                kittyin_action_event *events, size_t capacity) {
    return a ? kittyin_action_map_advance(&a->actions, elapsed_ms, events, capacity) : 0u;
}

size_t kb_input_adapter_release_all(kb_input_adapter *a,
                                    kittyin_action_event *events,
                                    size_t capacity) {
    return a ? kittyin_action_map_release_all(&a->actions, events, capacity) : 0u;
}

size_t kb_input_adapter_poll(kb_input_adapter *a, int64_t now_ms,
                             kittyin_action_event *events, size_t capacity) {
    kittyin_gamepad_event raw;
    size_t count = 0u;
    if (a == NULL) return 0u;
    kittyin_gamepads_poll(&a->gamepads, now_ms);
    while (kittyin_gamepads_next(&a->gamepads, &raw)) {
        count += kittyin_action_map_gamepad(&a->actions, &raw,
                                            count < capacity ? events + count : NULL,
                                            count < capacity ? capacity - count : 0u);
        if (count > capacity) count = capacity;
    }
    return count;
}

void kb_input_adapter_close(kb_input_adapter *a) {
    if (a != NULL) kittyin_gamepads_close(&a->gamepads);
}

uint32_t kb_input_action_key(kb_action action) {
    switch (action) {
    case KB_ACTION_AIM_LEFT: return KITTYKB_KEY_LEFT;
    case KB_ACTION_AIM_RIGHT: return KITTYKB_KEY_RIGHT;
    case KB_ACTION_AIM_FINE: return 'f';
    case KB_ACTION_POWER: return ' ';
    case KB_ACTION_POWER_UP: return KITTYKB_KEY_UP;
    case KB_ACTION_POWER_DOWN: return KITTYKB_KEY_DOWN;
    case KB_ACTION_SPIN_MODE: return 'j';
    case KB_ACTION_SPIN_LEFT: return 'j';
    case KB_ACTION_SPIN_RIGHT: return 'l';
    case KB_ACTION_SPIN_UP: return 'i';
    case KB_ACTION_SPIN_DOWN: return 'k';
    case KB_ACTION_ELEVATION_UP: return 'e';
    case KB_ACTION_ELEVATION_DOWN: return 'b';
    case KB_ACTION_CAMERA_LEFT: return 'c';
    case KB_ACTION_CAMERA_RIGHT: return 'v';
    case KB_ACTION_CAMERA_UP: return 'w';
    case KB_ACTION_CAMERA_DOWN: return 's';
    case KB_ACTION_OVERHEAD: return KITTYKB_KEY_TAB;
    case KB_ACTION_CONFIRM: return KITTYKB_KEY_ENTER;
    case KB_ACTION_CANCEL: return 'h';
    case KB_ACTION_POCKET_PREVIOUS: return '[';
    case KB_ACTION_POCKET_NEXT: return ']';
    case KB_ACTION_PAUSE: return 'p';
    case KB_ACTION_HELP: return 'h';
    case KB_ACTION_SETTINGS: return 'z';
    case KB_ACTION_AIM_GUIDE: return 'g';
    case KB_ACTION_REDUCED_MOTION: return 'x';
    case KB_ACTION_RERACK: return 'r';
    case KB_ACTION_QUIT: return 27u;
    case KB_ACTION_COUNT: break;
    }
    return 0u;
}

bool kb_input_local_coordinates(int raw_x, int raw_y, int origin_x, int origin_y, unsigned width,
                                unsigned height, double *x, double *y)
{
    if (!x || !y || !width || !height) return false;
    int px = raw_x - origin_x, py = raw_y - origin_y;
    if (px < 0) px = 0;
    else if (px >= (int)width) px = (int)width - 1;
    if (py < 0) py = 0;
    else if (py >= (int)height) py = (int)height - 1;
    *x = px;
    *y = py;
    return true;
}
