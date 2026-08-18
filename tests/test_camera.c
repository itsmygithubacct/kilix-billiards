#include "kb_camera.h"
#include "kb_physics.h"

#include <assert.h>
#include <math.h>

static bool near(double a,double b) { return fabs(a-b) < 1e-12; }

int main(void) {
    kb_camera camera;
    kb_physics_world world;
    uint64_t authority_before;
    const double cue[3]={.2,-.6,.028575};
    const double action[3]={-.3,.45,.028575};
    kb_camera_init(&camera);
    kb_physics_world_init(&world,NULL);
    kb_physics_ball_set(&world,0,(kb_vec3){cue[0],cue[1],cue[2]});
    authority_before=kb_physics_hash(&world);

    assert(camera.mode==KB_CAMERA_AIM);
    kb_camera_set_target(&camera,cue);
    assert(near(camera.target[0],cue[0])&&near(camera.target[1],cue[1]));
    kb_camera_track_action(&camera,action,1.0/60.0);
    assert(near(camera.target[0],cue[0])); /* Aim mode never follows action. */

    kb_camera_set_mode(&camera,KB_CAMERA_MOTION);
    kb_camera_track_action(&camera,action,1.0/60.0);
    assert(camera.target[0]<cue[0]&&camera.target[0]>action[0]);
    assert(camera.target[1]>cue[1]&&camera.target[1]<action[1]);
    assert(isfinite(camera.position[0])&&isfinite(camera.position[2]));

    kb_camera_set_reduced_motion(&camera,true);
    {double fixed[3]={camera.target[0],camera.target[1],camera.target[2]};
     kb_camera_track_action(&camera,(double[3]){.6,1.0,.028575},.25);
     assert(near(camera.target[0],fixed[0])&&near(camera.target[1],fixed[1]));}

    kb_camera_set_mode(&camera,KB_CAMERA_OVERHEAD);
    assert(camera.position[2]>3.0&&near(camera.position[0],camera.target[0]));
    kb_camera_track_action(&camera,action,.25);
    assert(camera.mode==KB_CAMERA_OVERHEAD);
    assert(kb_physics_hash(&world)==authority_before); /* Camera is presentation-only. */
    return 0;
}
