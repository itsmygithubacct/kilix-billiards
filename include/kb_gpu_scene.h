#ifndef KB_GPU_SCENE_H
#define KB_GPU_SCENE_H
#include "kb_camera.h"
#include "kb_gpu_platform.h"
#include "kb_physics.h"
#include "kb_pointer.h"
#include "kb_ui.h"
#include "kr3d_gl.h"
typedef struct kb_gpu_scene_stats {uint64_t texture_creates,texture_updates,texture_destroys,transient_allocations;} kb_gpu_scene_stats;
typedef struct kb_gpu_scene {
 kr3d_gl_device*d;kr3d_mesh_handle cube,sphere,quad;
 uint32_t *hud_staging,*settings_staging;
 kr3d_texture_handle ball_texture[KB_MAX_BALLS],help_texture,hud_texture,settings_texture;
 kr3d_material_handle cloth,wood,pocket,guide,cue,shadow,balls[KB_MAX_BALLS],help,hud,settings,cursor_dark,cursor_light,pivot,drag;
 kb_camera camera;bool camera_ready;
 kb_ui_hud_model hud_model;bool hud_ready;kb_settings settings_model;unsigned setting_row;bool settings_ready;kr3d_frame_result last_result;kb_gpu_scene_stats stats;
 kb_gpu_failure failure;
} kb_gpu_scene;
bool kb_gpu_scene_init(kb_gpu_scene*,unsigned,unsigned,bool);
bool kb_gpu_scene_init_fault(kb_gpu_scene*,unsigned,unsigned,bool,kr3d_gl_fault);
void kb_gpu_scene_destroy(kb_gpu_scene*);
void kb_gpu_scene_set_camera(kb_gpu_scene*,const kb_camera*);
const kr3d_frame_result *kb_gpu_scene_result(const kb_gpu_scene*);
kb_gpu_scene_stats kb_gpu_scene_get_stats(const kb_gpu_scene*);
kb_gpu_failure kb_gpu_scene_get_failure(const kb_gpu_scene*);
bool kb_gpu_scene_draw(kb_gpu_scene*,const kb_physics_world*,unsigned,unsigned,double,bool,bool,uint8_t,bool,const kb_ui_hud_model*,bool,const kb_settings*,unsigned,bool,const kb_pointer*);
#endif
