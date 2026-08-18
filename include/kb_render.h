#ifndef KB_RENDER_H
#define KB_RENDER_H

#include "kb_physics.h"
#include "kb_match.h"
#include "kb_camera.h"
#include "kb_ui.h"

#include <stdbool.h>
#include <stdint.h>

typedef enum kb_render_camera_mode { KB_RENDER_CAMERA_AIM=0, KB_RENDER_CAMERA_OVERHEAD } kb_render_camera_mode;
typedef struct kb_render_state {
    const kb_match *match;
    const kb_ui_hud_model *hud;
    double aim_turns, power, spin_x, spin_y, elevation;
    kb_render_camera_mode camera;
    const kb_camera *camera_view;
    bool charging, show_controls, show_aim_guide;
    uint8_t called_pocket;
    bool placing_cue, paused, help;
    const kb_settings *settings;
    bool settings_open;
    unsigned setting_row;
    const char *status;
    const kb_notice *notice;
    /* Pointer coordinates are normalized framebuffer coordinates in [0,1].
       They are presentation-only and deliberately do not enter game authority. */
    bool pointer_visible;
    double pointer_x, pointer_y;
    bool pointer_aim_active;
    double pointer_aim_x, pointer_aim_y;
    bool pointer_camera_drag;
    double pointer_drag_origin_x, pointer_drag_origin_y;
} kb_render_state;

typedef struct kb_renderer kb_renderer;
kb_renderer *kb_renderer_create(unsigned max_width,unsigned max_height);
void kb_renderer_destroy(kb_renderer *renderer);
bool kb_renderer_draw(kb_renderer *renderer,const kb_physics_world *world,
                      const kb_render_state *state,uint32_t *color,float *depth,
                      unsigned width,unsigned height);

bool kb_render_table_state_rgba(const kb_physics_world *world,
                                const kb_render_state *state,uint32_t *color,
                                float *depth,unsigned width,unsigned height);

bool kb_render_table_rgba(const kb_physics_world *world, uint32_t *color,
                          float *depth, unsigned width, unsigned height);

bool kb_render_table_ppm(const kb_physics_world *world, const char *path,
                         unsigned width, unsigned height);
bool kb_render_table_state_ppm(const kb_physics_world *world,
                               const kb_render_state *state,const char *path,
                               unsigned width,unsigned height);

#endif
