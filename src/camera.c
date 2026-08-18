#include "kb_camera.h"

#include <math.h>
#include <stddef.h>

#define KB_PI 3.14159265358979323846

static double clamp(double value, double low, double high) {
    if (!isfinite(value)) return low;
    if (value < low) return low;
    if (value > high) return high;
    return value;
}

static void recompute(kb_camera *camera) {
    double horizontal;
    if (camera->mode == KB_CAMERA_OVERHEAD) {
        camera->position[0] = camera->target[0];
        camera->position[1] = camera->target[1] - 0.001;
        camera->position[2] = camera->target[2] + 3.2;
        return;
    }
    horizontal = camera->distance * cos(camera->pitch);
    camera->position[0] = camera->target[0] - horizontal * cos(camera->yaw);
    camera->position[1] = camera->target[1] - horizontal * sin(camera->yaw);
    camera->position[2] = camera->target[2] + camera->distance * sin(camera->pitch);
}

void kb_camera_init(kb_camera *camera) {
    if (camera == NULL) return;
    *camera = (kb_camera){.mode = KB_CAMERA_AIM, .yaw = KB_PI * 0.5,
                          .pitch = 0.42, .distance = 1.15,
                          .target = {0.0, -0.45, 0.028575}};
    recompute(camera);
}

void kb_camera_set_target(kb_camera *camera, const double target[3]) {
    if (camera == NULL || target == NULL || !isfinite(target[0]) ||
        !isfinite(target[1]) || !isfinite(target[2])) return;
    camera->target[0] = target[0];
    camera->target[1] = target[1];
    camera->target[2] = target[2];
    recompute(camera);
}

void kb_camera_orbit(kb_camera *camera, double yaw_delta, double pitch_delta) {
    if (camera == NULL || !isfinite(yaw_delta) || !isfinite(pitch_delta)) return;
    camera->yaw = remainder(camera->yaw + yaw_delta, 2.0 * KB_PI);
    camera->pitch = clamp(camera->pitch + pitch_delta, 0.12, 1.25);
    recompute(camera);
}

void kb_camera_set_mode(kb_camera *camera, kb_camera_mode mode) {
    if (camera == NULL || mode < KB_CAMERA_AIM || mode > KB_CAMERA_MOTION) return;
    camera->mode = mode;
    recompute(camera);
}

void kb_camera_set_reduced_motion(kb_camera *camera, bool reduced_motion) {
    if (camera == NULL) return;
    camera->reduced_motion = reduced_motion;
}

void kb_camera_track_action(kb_camera *camera, const double target[3], double dt) {
    double blend;
    size_t i;
    if (camera == NULL || target == NULL || camera->mode != KB_CAMERA_MOTION ||
        camera->reduced_motion || !isfinite(dt) || dt <= 0.0 ||
        !isfinite(target[0]) || !isfinite(target[1]) || !isfinite(target[2])) return;
    dt = clamp(dt, 0.0, 0.25);
    blend = 1.0 - exp(-6.0 * dt);
    for (i = 0; i < 3; ++i)
        camera->target[i] += (target[i] - camera->target[i]) * blend;
    recompute(camera);
}

void kb_camera_update(kb_camera *camera, double dt) {
    (void)dt;
    if (camera == NULL) return;
    recompute(camera);
}
