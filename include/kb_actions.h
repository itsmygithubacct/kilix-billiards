#ifndef KB_ACTIONS_H
#define KB_ACTIONS_H

#include <stdbool.h>
#include <stdint.h>

typedef enum kb_action {
    KB_ACTION_AIM_LEFT = 0,
    KB_ACTION_AIM_RIGHT,
    KB_ACTION_AIM_FINE,
    KB_ACTION_POWER,
    KB_ACTION_SPIN_MODE,
    KB_ACTION_SPIN_LEFT,
    KB_ACTION_SPIN_RIGHT,
    KB_ACTION_SPIN_UP,
    KB_ACTION_SPIN_DOWN,
    KB_ACTION_OVERHEAD,
    KB_ACTION_CONFIRM,
    KB_ACTION_CANCEL,
    KB_ACTION_POWER_UP,
    KB_ACTION_POWER_DOWN,
    KB_ACTION_ELEVATION_UP,
    KB_ACTION_ELEVATION_DOWN,
    KB_ACTION_CAMERA_LEFT,
    KB_ACTION_CAMERA_RIGHT,
    KB_ACTION_CAMERA_UP,
    KB_ACTION_CAMERA_DOWN,
    KB_ACTION_POCKET_PREVIOUS,
    KB_ACTION_POCKET_NEXT,
    KB_ACTION_PAUSE,
    KB_ACTION_HELP,
    KB_ACTION_SETTINGS,
    KB_ACTION_AIM_GUIDE,
    KB_ACTION_REDUCED_MOTION,
    KB_ACTION_RERACK,
    KB_ACTION_QUIT,
    KB_ACTION_COUNT
} kb_action;

typedef struct kb_action_state {
    bool held[KB_ACTION_COUNT];
    bool pressed[KB_ACTION_COUNT];
    bool released[KB_ACTION_COUNT];
    uint64_t serial;
} kb_action_state;

void kb_actions_begin_frame(kb_action_state *state);
void kb_actions_set(kb_action_state *state, kb_action action, bool down);
void kb_actions_release_all(kb_action_state *state);
bool kb_action_from_ascii(unsigned char key, kb_action *action);

#endif
