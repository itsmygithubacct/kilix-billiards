#ifndef KB_GFX_INTERNAL_H
#define KB_GFX_INTERNAL_H

#include "kb_gfx.h"

typedef struct kb_gfx_ops {
    bool (*mesh)(void *device, const kr3d_mesh_desc *desc, kr3d_mesh_handle *out, kr3d_error *e);
    bool (*texture)(void *device, const kr3d_texture_desc *desc, kr3d_texture_handle *out, kr3d_error *e);
    bool (*texture_update)(void *device, kr3d_texture_handle handle, const kr3d_texture_update_desc *desc,
                           kr3d_error *e);
    void (*texture_destroy)(void *device, kr3d_texture_handle handle);
    bool (*material)(void *device, const kr3d_material_desc *desc, kr3d_material_handle *out, kr3d_error *e);
    void (*material_destroy)(void *device, kr3d_material_handle handle);
    bool (*begin)(void *device, const kr3d_frame_desc *desc, kr3d_error *e);
    bool (*draw)(void *device, const kr3d_draw_desc *desc, kr3d_error *e);
    bool (*end)(void *device, kr3d_frame_result *result, kr3d_error *e);
    void (*destroy)(void *device);
} kb_gfx_ops;

struct kb_gfx {
    void *device;
    const kb_gfx_ops *ops;
    kb_gfx_kind kind;
    bool srgb_output;
    char error[128];
};

#endif
