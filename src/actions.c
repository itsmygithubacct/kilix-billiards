#include "kb_actions.h"

#include <string.h>

void kb_actions_begin_frame(kb_action_state *state) {
    if (state == NULL) return;
    memset(state->pressed, 0, sizeof(state->pressed));
    memset(state->released, 0, sizeof(state->released));
}

void kb_actions_set(kb_action_state *state, kb_action action, bool down) {
    size_t index = (size_t)action;
    if (state == NULL || index >= (size_t)KB_ACTION_COUNT) return;
    if (state->held[index] == down) return;
    state->held[index] = down;
    state->pressed[index] = down;
    state->released[index] = !down;
    state->serial++;
}

void kb_actions_release_all(kb_action_state *state) {
    size_t i;
    if (state == NULL) return;
    for (i = 0; i < (size_t)KB_ACTION_COUNT; ++i) {
        if (state->held[i]) kb_actions_set(state, (kb_action)i, false);
    }
}

bool kb_action_from_ascii(unsigned char key, kb_action *action) {
    kb_action mapped;
    switch (key) {
    case 'a': case 'A': mapped = KB_ACTION_AIM_LEFT; break;
    case 'd': case 'D': mapped = KB_ACTION_AIM_RIGHT; break;
    case 'f': case 'F': mapped = KB_ACTION_AIM_FINE; break;
    case ' ': mapped = KB_ACTION_POWER; break;
    case 's': case 'S': mapped = KB_ACTION_SPIN_MODE; break;
    case 'j': case 'J': mapped = KB_ACTION_SPIN_LEFT; break;
    case 'l': case 'L': mapped = KB_ACTION_SPIN_RIGHT; break;
    case 'i': case 'I': mapped = KB_ACTION_SPIN_UP; break;
    case 'k': case 'K': mapped = KB_ACTION_SPIN_DOWN; break;
    case '\t': mapped = KB_ACTION_OVERHEAD; break;
    case '\r': case '\n': mapped = KB_ACTION_CONFIRM; break;
    case 27: mapped = KB_ACTION_CANCEL; break;
    default: return false;
    }
    if (action != NULL) *action = mapped;
    return true;
}

