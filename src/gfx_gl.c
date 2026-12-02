#define GL_GLEXT_PROTOTYPES 1
#include "kb_gfx.h"
#include "kb_gfx_internal.h"
#include "kr3d_gl.h"

#include <GL/gl.h>
#include <GL/glext.h>
#include <stdlib.h>

static bool gl_mesh(void *d, const kr3d_mesh_desc *desc, kr3d_mesh_handle *out, kr3d_error *e)
{
    return kr3d_gl_mesh_create(d, desc, out, e);
}
static bool gl_texture(void *d, const kr3d_texture_desc *desc, kr3d_texture_handle *out, kr3d_error *e)
{
    return kr3d_gl_texture_create(d, desc, out, e);
}
static bool gl_texture_update(void *d, kr3d_texture_handle h, const kr3d_texture_update_desc *desc,
                              kr3d_error *e)
{
    return kr3d_gl_texture_update(d, h, desc, e);
}
static void gl_texture_destroy(void *d, kr3d_texture_handle h) { kr3d_gl_texture_destroy(d, h); }
static bool gl_material(void *d, const kr3d_material_desc *desc, kr3d_material_handle *out, kr3d_error *e)
{
    return kr3d_gl_material_create(d, desc, out, e);
}
static void gl_material_destroy(void *d, kr3d_material_handle h) { kr3d_gl_material_destroy(d, h); }
static bool gl_begin(void *d, const kr3d_frame_desc *desc, kr3d_error *e)
{
    return kr3d_gl_frame_begin(d, desc, e);
}
static bool gl_draw(void *d, const kr3d_draw_desc *desc, kr3d_error *e) { return kr3d_gl_draw(d, desc, e); }
static bool gl_end(void *d, kr3d_frame_result *r, kr3d_error *e) { return kr3d_gl_frame_end(d, r, e); }
static void gl_destroy(void *d) { kr3d_gl_device_destroy(d); }

static const kb_gfx_ops gl_ops = {gl_mesh, gl_texture, gl_texture_update, gl_texture_destroy,
                                  gl_material, gl_material_destroy, gl_begin, gl_draw, gl_end, gl_destroy};

/* The provider enables GL_FRAMEBUFFER_SRGB, which only has an effect when
 * the bound default framebuffer is sRGB-capable.  Drivers do not report that
 * reliably through COLOR_ENCODING, so measure it: clear to 50% grey with
 * sRGB writes enabled and read the pixel back (128 linear, ~188 encoded). */
static bool framebuffer_is_srgb(void)
{
    unsigned char px[4] = {0, 0, 0, 0};
    GLfloat previous[4] = {0, 0, 0, 0};
    while (glGetError() != GL_NO_ERROR) {
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glGetFloatv(GL_COLOR_CLEAR_VALUE, previous);
    glEnable(GL_FRAMEBUFFER_SRGB);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0.5f, 0.5f, 0.5f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glClearColor(previous[0], previous[1], previous[2], previous[3]);
    if (glGetError() != GL_NO_ERROR) return false;
    return px[0] > 160u;
}

kb_gfx *kb_gfx_create_gl(unsigned max_width, unsigned max_height, bool readback)
{
    kb_gfx *g = calloc(1, sizeof(*g));
    kr3d_error e = {0};
    if (!g) return NULL;
    if (max_width < 4096u) max_width = 4096u;
    if (max_height < 4096u) max_height = 4096u;
    kr3d_device_desc desc = {sizeof desc, 64, 64, 128, max_width, max_height};
    kr3d_gl_options options = {sizeof options, readback, readback, KR3D_GL_FAULT_NONE};
    kr3d_gl_device *d = NULL;
    if (!kr3d_gl_device_create(&desc, &options, &d, &e)) {
        free(g);
        return NULL;
    }
    g->device = d;
    g->ops = &gl_ops;
    g->kind = KB_GFX_GL;
    g->srgb_output = framebuffer_is_srgb();
    return g;
}
