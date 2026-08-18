#include "kb_actions.h"
#include "kb_camera.h"

#include <assert.h>
#include <math.h>

int main(void) {
    kb_action_state state = {0};
    kb_action action;
    kb_camera camera;
    double old_x;
    assert(kb_action_from_ascii('a', &action) && action == KB_ACTION_AIM_LEFT);
    assert(!kb_action_from_ascii('?', &action));
    kb_actions_set(&state, KB_ACTION_POWER, true);
    assert(state.held[KB_ACTION_POWER] && state.pressed[KB_ACTION_POWER]);
    kb_actions_begin_frame(&state);
    assert(state.held[KB_ACTION_POWER] && !state.pressed[KB_ACTION_POWER]);
    kb_actions_release_all(&state);
    assert(!state.held[KB_ACTION_POWER] && state.released[KB_ACTION_POWER]);
    kb_camera_init(&camera);
    old_x = camera.position[0];
    kb_camera_orbit(&camera, 0.2, 0.0);
    assert(isfinite(camera.position[0]) && camera.position[0] != old_x);
    {
        double old_z = camera.position[2];
        kb_camera_orbit(&camera, 0.0, 0.2);
        assert(camera.position[2] > old_z);
    }
    kb_camera_set_mode(&camera, KB_CAMERA_OVERHEAD);
    assert(camera.position[2] > 3.0);
    return 0;
}
