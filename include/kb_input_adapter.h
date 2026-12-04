#ifndef KB_INPUT_ADAPTER_H
#define KB_INPUT_ADAPTER_H

#include "kb_actions.h"
#include "kitty_input_posix.h"

#include <stddef.h>
#include <stdint.h>

#define KB_INPUT_EVENT_CAPACITY 32u
#define KB_INPUT_DEAD_ZONE 8000
#define KB_INPUT_REPEAT_DELAY_MS 350u
#define KB_INPUT_REPEAT_INTERVAL_MS 90u

typedef struct kb_input_adapter {
    kittyin_action_map actions;
    kittyin_gamepads gamepads;
} kb_input_adapter;

void kb_input_adapter_init(kb_input_adapter *adapter);
size_t kb_input_adapter_key(kb_input_adapter *adapter,
                            const kittykb_event *key,
                            kittyin_action_event *events, size_t capacity);
size_t kb_input_adapter_gamepad(kb_input_adapter *adapter,
                                const kittyin_gamepad_event *gamepad,
                                kittyin_action_event *events, size_t capacity);
size_t kb_input_adapter_advance(kb_input_adapter *adapter, uint32_t elapsed_ms,
                                kittyin_action_event *events, size_t capacity);
size_t kb_input_adapter_release_all(kb_input_adapter *adapter,
                                    kittyin_action_event *events,
                                    size_t capacity);
size_t kb_input_adapter_poll(kb_input_adapter *adapter, int64_t now_ms,
                             kittyin_action_event *events, size_t capacity);
void kb_input_adapter_close(kb_input_adapter *adapter);
uint32_t kb_input_action_key(kb_action action);
/* Terminal pixel position relative to the game's origin, clamped into the
 * width x height frame.  False for a zero-sized frame. */
bool kb_input_local_coordinates(int raw_x, int raw_y, int origin_x, int origin_y, unsigned width,
                                unsigned height, double *x, double *y);

#endif
