#include "kb_actions.h"

#include <assert.h>

int main(void) {
    kb_action_state state = {0};
    kb_action action;
    assert(kb_action_from_ascii('a', &action) && action == KB_ACTION_AIM_LEFT);
    assert(!kb_action_from_ascii('?', &action));
    kb_actions_set(&state, KB_ACTION_POWER, true);
    assert(state.held[KB_ACTION_POWER] && state.pressed[KB_ACTION_POWER]);
    kb_actions_begin_frame(&state);
    assert(state.held[KB_ACTION_POWER] && !state.pressed[KB_ACTION_POWER]);
    kb_actions_release_all(&state);
    assert(!state.held[KB_ACTION_POWER] && state.released[KB_ACTION_POWER]);
    return 0;
}
