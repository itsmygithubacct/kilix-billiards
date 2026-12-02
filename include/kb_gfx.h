#ifndef KB_GFX_H
#define KB_GFX_H

/*
 * Thin backend abstraction over the two kilix-render-3d devices so a single
 * scene builder drives both the deterministic scalar renderer (Kitty
 * graphics) and the native OpenGL renderer.
 *
 * Colors are authored in display (sRGB) space.  When the GL framebuffer
 * encodes to sRGB, the GL backend decodes material colors, texels and the
 * clear color and re-maps the light terms so both backends produce matching
 * images.
 */

#include "kr3d.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct kb_gfx kb_gfx;

typedef enum kb_gfx_kind { KB_GFX_SOFT = 0, KB_GFX_GL } kb_gfx_kind;

typedef struct kb_gfx_texture_desc {
    uint32_t width, height;
    const uint32_t *rgba;
    bool repeat;
    bool bilinear;
    bool mipmaps;
} kb_gfx_texture_desc;

typedef struct kb_gfx_frame {
    unsigned width, height;
    uint32_t *color; /* soft backend target; ignored by GL */
    float *depth;
    uint32_t clear_rgba;
    kr3d_mat4 view, projection;
    kr3d_vec3 light_direction;
    float ambient, directional;
} kb_gfx_frame;

kb_gfx *kb_gfx_create_soft(unsigned max_width, unsigned max_height);
/* Requires a current OpenGL 3.3 core context.  Returns NULL when the binary
 * has no GL backend or creation fails. */
kb_gfx *kb_gfx_create_gl(unsigned max_width, unsigned max_height, bool readback);
void kb_gfx_destroy(kb_gfx *gfx);
kb_gfx_kind kb_gfx_get_kind(const kb_gfx *gfx);
const char *kb_gfx_error(const kb_gfx *gfx);
/* True when the backend output is sRGB-encoded (GL with an sRGB framebuffer). */
bool kb_gfx_srgb_output(const kb_gfx *gfx);
void kb_gfx_force_srgb_output(kb_gfx *gfx, bool srgb);

bool kb_gfx_mesh(kb_gfx *gfx, const kr3d_mesh_desc *desc, kr3d_mesh_handle *out);
bool kb_gfx_texture(kb_gfx *gfx, const kb_gfx_texture_desc *desc, kr3d_texture_handle *out);
bool kb_gfx_texture_update(kb_gfx *gfx, kr3d_texture_handle texture, uint32_t x, uint32_t y,
                           uint32_t width, uint32_t height, const uint32_t *rgba);
void kb_gfx_texture_destroy(kb_gfx *gfx, kr3d_texture_handle texture);
bool kb_gfx_material(kb_gfx *gfx, kr3d_texture_handle texture, uint32_t rgba, uint32_t flags,
                     kr3d_alpha_mode alpha, float roughness, float specular,
                     kr3d_material_handle *out);
void kb_gfx_material_destroy(kb_gfx *gfx, kr3d_material_handle material);

bool kb_gfx_begin(kb_gfx *gfx, const kb_gfx_frame *frame);
bool kb_gfx_draw(kb_gfx *gfx, kr3d_mesh_handle mesh, kr3d_material_handle material,
                 kr3d_mat4 model);
bool kb_gfx_end(kb_gfx *gfx, kr3d_frame_result *result);

/* sRGB helpers shared with the overlay uploader. */
uint32_t kb_gfx_srgb_to_linear_rgba(uint32_t rgba);
kr3d_mat4 kb_gfx_mat4_inverse(kr3d_mat4 m, bool *ok);

#endif
