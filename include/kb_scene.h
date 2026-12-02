#ifndef KB_SCENE_H
#define KB_SCENE_H

/*
 * The 3D billiards scene, built once from procedural geometry and optional
 * texture art, and rendered identically through either kb_gfx backend.
 */

#include "kb_canvas.h"
#include "kb_gfx.h"
#include "kb_physics.h"

#include <stdbool.h>
#include <stdint.h>

#define KB_SCENE_MAX_LINES 24
#define KB_SCENE_MAX_RINGS 24
#define KB_SCENE_MAX_FLASHES 8

typedef enum kb_scene_color {
    KB_SCENE_WHITE = 0,
    KB_SCENE_WHITE_SOFT,
    KB_SCENE_GOLD,
    KB_SCENE_CYAN,
    KB_SCENE_RED,
    KB_SCENE_GREEN,
    KB_SCENE_COLOR_COUNT
} kb_scene_color;

typedef struct kb_scene_line {
    float x0, y0, x1, y1;
    float width;
    kb_scene_color color;
    bool dashed;
} kb_scene_line;

typedef struct kb_scene_ring {
    float x, y, radius, thickness;
    kb_scene_color color;
} kb_scene_ring;

typedef struct kb_scene_flash {
    float x, y;
    float t; /* 0..1 animation phase */
} kb_scene_flash;

typedef struct kb_scene_view {
    const kb_physics_world *world;
    double eye[3], target[3], up[3];
    float fov_y;
    uint32_t cloth_rgb;
    /* Cue stick. */
    bool show_cue;
    double cue_angle;     /* radians, direction the shot travels */
    double cue_elevation; /* radians */
    double cue_pull;      /* tip distance behind the cue-ball surface */
    double cue_tip_x, cue_tip_y; /* -1..1 strike offset (english, follow) */
    /* Aim decals drawn on the cloth. */
    kb_scene_line lines[KB_SCENE_MAX_LINES];
    int line_count;
    kb_scene_ring rings[KB_SCENE_MAX_RINGS];
    int ring_count;
    bool ghost_ball;
    double ghost_x, ghost_y;
    /* Ball-in-hand placement ghost. */
    bool placement;
    bool placement_valid;
    /* Called/targeted pocket highlight (-1 for none). */
    int highlight_pocket;
    kb_scene_flash flashes[KB_SCENE_MAX_FLASHES];
    int flash_count;
    float time;
    bool show_room;
    bool skip_world; /* only clear and draw the overlay (full-screen menus) */
} kb_scene_view;

typedef struct kb_scene kb_scene;

/* Loads optional textures below the data root; missing art falls back to
 * procedural materials.  The scene keeps a reference to gfx. */
kb_scene *kb_scene_create(kb_gfx *gfx, const kb_physics_profile *profile);
void kb_scene_destroy(kb_scene *scene);
const char *kb_scene_error(const kb_scene *scene);
/* Number of art textures that were found and loaded. */
int kb_scene_art_loaded(const kb_scene *scene);

/* Renders the scene.  For the soft backend color/depth receive the frame and
 * the overlay (if any) is composited on the CPU.  For GL the overlay is
 * uploaded as a texture (only changed tiles) and drawn last. */
bool kb_scene_render(kb_scene *scene, const kb_scene_view *view, unsigned width, unsigned height,
                     uint32_t *color, float *depth, const kb_canvas *overlay,
                     kr3d_frame_result *result);

kb_scene_view kb_scene_view_default(const kb_physics_world *world);
void kb_scene_add_line(kb_scene_view *view, float x0, float y0, float x1, float y1, float width,
                       kb_scene_color color, bool dashed);
void kb_scene_add_ring(kb_scene_view *view, float x, float y, float radius, float thickness,
                       kb_scene_color color);
/* Projects a world point to framebuffer pixels; false when behind camera. */
bool kb_scene_project(const kb_scene_view *view, unsigned width, unsigned height, const double world[3],
                      double *px, double *py);
/* Casts a framebuffer pixel onto the plane z = plane_z. */
bool kb_scene_unproject(const kb_scene_view *view, unsigned width, unsigned height, double px, double py,
                        double plane_z, double out[3]);

#endif
