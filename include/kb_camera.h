#ifndef KB_CAMERA_H
#define KB_CAMERA_H

#include <stdbool.h>

typedef enum kb_camera_mode {
    KB_CAMERA_AIM = 0,
    KB_CAMERA_OVERHEAD,
    KB_CAMERA_MOTION
} kb_camera_mode;

typedef struct kb_camera {
    kb_camera_mode mode;
    double yaw;
    double pitch;
    double distance;
    double target[3];
    double position[3];
    bool reduced_motion;
} kb_camera;

void kb_camera_init(kb_camera *camera);
void kb_camera_set_target(kb_camera *camera, const double target[3]);
void kb_camera_orbit(kb_camera *camera, double yaw_delta, double pitch_delta);
void kb_camera_set_mode(kb_camera *camera, kb_camera_mode mode);
void kb_camera_set_reduced_motion(kb_camera *camera, bool reduced_motion);
/* Smoothly follows a presentation target only while in motion-camera mode. */
void kb_camera_track_action(kb_camera *camera, const double target[3], double dt);
void kb_camera_update(kb_camera *camera, double dt);

#endif
