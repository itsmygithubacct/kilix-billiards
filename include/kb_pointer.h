#ifndef KB_POINTER_H
#define KB_POINTER_H

#include "kb_camera.h"
#include "kb_physics.h"

#include <stdbool.h>

typedef struct kb_pointer {
    double x,y;
    double picked[3];
    double right_origin_x,right_origin_y;
    double right_origin_yaw,right_origin_pitch;
    double left_origin_x,left_origin_y;
    double table_half_width,table_half_length;
    bool visible,left_down,right_down,has_pick;
} kb_pointer;

void kb_pointer_init(kb_pointer *pointer);
void kb_pointer_set_table_bounds(kb_pointer *pointer,double half_width,
                                 double half_length);
bool kb_pointer_local_coordinates(int raw_x,int raw_y,int origin_x,int origin_y,
                                  unsigned width,unsigned height,double *x,double *y);
void kb_pointer_focus_lost(kb_pointer *pointer);
bool kb_pointer_pick(const kb_camera *camera,double pixel_x,double pixel_y,
                     double width,double height,double plane_z,double out[3]);
bool kb_pointer_move(kb_pointer *pointer,kb_camera *camera,double x,double y,
                     double width,double height,double plane_z,
                     const kb_ball *cue,double *aim_turns);
bool kb_pointer_button(kb_pointer *pointer,kb_camera *camera,unsigned button,
                       bool pressed,double width,double height,double plane_z,
                       const kb_ball *cue,double *aim_turns);
void kb_pointer_wheel(kb_pointer *pointer,kb_camera *camera,int wheel_y);

#endif
