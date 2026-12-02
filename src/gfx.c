#include "kb_gfx.h"
#include "kb_gfx_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static float srgb_decode(float c)
{
    return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}

static uint8_t decode_table[256];
static bool decode_ready;

static void ensure_decode_table(void)
{
    if (decode_ready) return;
    for (unsigned i = 0; i < 256; ++i) {
        float v = srgb_decode((float)i / 255.0f) * 255.0f + 0.5f;
        decode_table[i] = (uint8_t)(v > 255.0f ? 255.0f : v);
    }
    decode_ready = true;
}

uint32_t kb_gfx_srgb_to_linear_rgba(uint32_t c)
{
    ensure_decode_table();
    return (uint32_t)decode_table[c & 255u] | ((uint32_t)decode_table[(c >> 8u) & 255u] << 8u) |
           ((uint32_t)decode_table[(c >> 16u) & 255u] << 16u) | (c & UINT32_C(0xff000000));
}

kr3d_mat4 kb_gfx_mat4_inverse(kr3d_mat4 m, bool *ok)
{
    const float *a = m.m;
    float inv[16];
    inv[0] = a[5] * a[10] * a[15] - a[5] * a[11] * a[14] - a[9] * a[6] * a[15] + a[9] * a[7] * a[14] + a[13] * a[6] * a[11] - a[13] * a[7] * a[10];
    inv[4] = -a[4] * a[10] * a[15] + a[4] * a[11] * a[14] + a[8] * a[6] * a[15] - a[8] * a[7] * a[14] - a[12] * a[6] * a[11] + a[12] * a[7] * a[10];
    inv[8] = a[4] * a[9] * a[15] - a[4] * a[11] * a[13] - a[8] * a[5] * a[15] + a[8] * a[7] * a[13] + a[12] * a[5] * a[11] - a[12] * a[7] * a[9];
    inv[12] = -a[4] * a[9] * a[14] + a[4] * a[10] * a[13] + a[8] * a[5] * a[14] - a[8] * a[6] * a[13] - a[12] * a[5] * a[10] + a[12] * a[6] * a[9];
    inv[1] = -a[1] * a[10] * a[15] + a[1] * a[11] * a[14] + a[9] * a[2] * a[15] - a[9] * a[3] * a[14] - a[13] * a[2] * a[11] + a[13] * a[3] * a[10];
    inv[5] = a[0] * a[10] * a[15] - a[0] * a[11] * a[14] - a[8] * a[2] * a[15] + a[8] * a[3] * a[14] + a[12] * a[2] * a[11] - a[12] * a[3] * a[10];
    inv[9] = -a[0] * a[9] * a[15] + a[0] * a[11] * a[13] + a[8] * a[1] * a[15] - a[8] * a[3] * a[13] - a[12] * a[1] * a[11] + a[12] * a[3] * a[9];
    inv[13] = a[0] * a[9] * a[14] - a[0] * a[10] * a[13] - a[8] * a[1] * a[14] + a[8] * a[2] * a[13] + a[12] * a[1] * a[10] - a[12] * a[2] * a[9];
    inv[2] = a[1] * a[6] * a[15] - a[1] * a[7] * a[14] - a[5] * a[2] * a[15] + a[5] * a[3] * a[14] + a[13] * a[2] * a[7] - a[13] * a[3] * a[6];
    inv[6] = -a[0] * a[6] * a[15] + a[0] * a[7] * a[14] + a[4] * a[2] * a[15] - a[4] * a[3] * a[14] - a[12] * a[2] * a[7] + a[12] * a[3] * a[6];
    inv[10] = a[0] * a[5] * a[15] - a[0] * a[7] * a[13] - a[4] * a[1] * a[15] + a[4] * a[3] * a[13] + a[12] * a[1] * a[7] - a[12] * a[3] * a[5];
    inv[14] = -a[0] * a[5] * a[14] + a[0] * a[6] * a[13] + a[4] * a[1] * a[14] - a[4] * a[2] * a[13] - a[12] * a[1] * a[6] + a[12] * a[2] * a[5];
    inv[3] = -a[1] * a[6] * a[11] + a[1] * a[7] * a[10] + a[5] * a[2] * a[11] - a[5] * a[3] * a[10] - a[9] * a[2] * a[7] + a[9] * a[3] * a[6];
    inv[7] = a[0] * a[6] * a[11] - a[0] * a[7] * a[10] - a[4] * a[2] * a[11] + a[4] * a[3] * a[10] + a[8] * a[2] * a[7] - a[8] * a[3] * a[6];
    inv[11] = -a[0] * a[5] * a[11] + a[0] * a[7] * a[9] + a[4] * a[1] * a[11] - a[4] * a[3] * a[9] - a[8] * a[1] * a[7] + a[8] * a[3] * a[5];
    inv[15] = a[0] * a[5] * a[10] - a[0] * a[6] * a[9] - a[4] * a[1] * a[10] + a[4] * a[2] * a[9] + a[8] * a[1] * a[6] - a[8] * a[2] * a[5];
    float det = a[0] * inv[0] + a[1] * inv[4] + a[2] * inv[8] + a[3] * inv[12];
    kr3d_mat4 out = {{0}};
    if (!isfinite(det) || fabsf(det) < 1e-20f) {
        if (ok) *ok = false;
        return kr3d_mat4_identity();
    }
    for (int i = 0; i < 16; ++i) out.m[i] = inv[i] / det;
    if (ok) *ok = true;
    return out;
}

/* --- soft backend ------------------------------------------------------ */

static bool soft_mesh(void *d, const kr3d_mesh_desc *desc, kr3d_mesh_handle *out, kr3d_error *e)
{
    return kr3d_mesh_create(d, desc, out, e);
}
static bool soft_texture(void *d, const kr3d_texture_desc *desc, kr3d_texture_handle *out, kr3d_error *e)
{
    return kr3d_texture_create(d, desc, out, e);
}
static bool soft_texture_update(void *d, kr3d_texture_handle h, const kr3d_texture_update_desc *desc,
                                kr3d_error *e)
{
    return kr3d_texture_update(d, h, desc, e);
}
static void soft_texture_destroy(void *d, kr3d_texture_handle h) { kr3d_texture_destroy(d, h); }
static bool soft_material(void *d, const kr3d_material_desc *desc, kr3d_material_handle *out, kr3d_error *e)
{
    return kr3d_material_create(d, desc, out, e);
}
static void soft_material_destroy(void *d, kr3d_material_handle h) { kr3d_material_destroy(d, h); }
static bool soft_begin(void *d, const kr3d_frame_desc *desc, kr3d_error *e)
{
    return kr3d_frame_begin(d, desc, e);
}
static bool soft_draw(void *d, const kr3d_draw_desc *desc, kr3d_error *e) { return kr3d_draw(d, desc, e); }
static bool soft_end(void *d, kr3d_frame_result *r, kr3d_error *e) { return kr3d_frame_end(d, r, e); }
static void soft_destroy(void *d) { kr3d_device_destroy(d); }

static const kb_gfx_ops soft_ops = {soft_mesh, soft_texture, soft_texture_update, soft_texture_destroy,
                                    soft_material, soft_material_destroy, soft_begin, soft_draw,
                                    soft_end, soft_destroy};

kb_gfx *kb_gfx_create_soft(unsigned max_width, unsigned max_height)
{
    kb_gfx *g = calloc(1, sizeof(*g));
    kr3d_error e = {0};
    if (!g) return NULL;
    if (max_width < 2048u) max_width = 2048u;
    if (max_height < 2048u) max_height = 2048u;
    kr3d_device_desc desc = {sizeof desc, 64, 64, 128, max_width, max_height};
    kr3d_device *d = NULL;
    if (!kr3d_device_create(&desc, &d, &e)) {
        free(g);
        return NULL;
    }
    g->device = d;
    g->ops = &soft_ops;
    g->kind = KB_GFX_SOFT;
    return g;
}

#ifndef KB_HAVE_GPU
kb_gfx *kb_gfx_create_gl(unsigned max_width, unsigned max_height, bool readback)
{
    (void)max_width;
    (void)max_height;
    (void)readback;
    return NULL;
}
#endif

void kb_gfx_destroy(kb_gfx *g)
{
    if (!g) return;
    if (g->device && g->ops) g->ops->destroy(g->device);
    free(g);
}

kb_gfx_kind kb_gfx_get_kind(const kb_gfx *g) { return g ? g->kind : KB_GFX_SOFT; }
const char *kb_gfx_error(const kb_gfx *g) { return g ? g->error : "no graphics device"; }
bool kb_gfx_srgb_output(const kb_gfx *g) { return g && g->srgb_output; }
void kb_gfx_force_srgb_output(kb_gfx *g, bool srgb)
{
    if (g) g->srgb_output = srgb;
}

static bool record(kb_gfx *g, bool ok, const kr3d_error *e, const char *what)
{
    if (!ok && g) (void)snprintf(g->error, sizeof g->error, "%s: %s", what, e && e->message[0] ? e->message : "failed");
    return ok;
}

bool kb_gfx_mesh(kb_gfx *g, const kr3d_mesh_desc *desc, kr3d_mesh_handle *out)
{
    kr3d_error e = {0};
    if (!g || !desc || !out) return false;
    return record(g, g->ops->mesh(g->device, desc, out, &e), &e, "mesh");
}

static uint32_t *mip_chain(const uint32_t *src, uint32_t w, uint32_t h, uint32_t *levels, bool decode)
{
    uint32_t count = 1, tw = w, th = h;
    size_t total = (size_t)w * h;
    while (tw > 1 || th > 1) {
        tw = tw > 1 ? tw / 2 : 1;
        th = th > 1 ? th / 2 : 1;
        total += (size_t)tw * th;
        ++count;
    }
    uint32_t *out = malloc(total * sizeof(uint32_t));
    if (!out) return NULL;
    for (size_t i = 0; i < (size_t)w * h; ++i) out[i] = decode ? kb_gfx_srgb_to_linear_rgba(src[i]) : src[i];
    size_t at = 0, next = (size_t)w * h;
    tw = w;
    th = h;
    for (uint32_t level = 1; level < count; ++level) {
        uint32_t dw = tw > 1 ? tw / 2 : 1, dh = th > 1 ? th / 2 : 1;
        for (uint32_t y = 0; y < dh; ++y)
            for (uint32_t x = 0; x < dw; ++x) {
                uint32_t sum[4] = {0, 0, 0, 0}, n = 0;
                for (uint32_t yy = 0; yy < 2 && y * 2 + yy < th; ++yy)
                    for (uint32_t xx = 0; xx < 2 && x * 2 + xx < tw; ++xx) {
                        uint32_t v = out[at + (size_t)(y * 2 + yy) * tw + x * 2 + xx];
                        for (unsigned c = 0; c < 4; ++c) sum[c] += (v >> (c * 8u)) & 255u;
                        ++n;
                    }
                uint32_t v = 0;
                for (unsigned c = 0; c < 4; ++c) v |= ((sum[c] + n / 2u) / n) << (c * 8u);
                out[next + (size_t)y * dw + x] = v;
            }
        at = next;
        next += (size_t)dw * dh;
        tw = dw;
        th = dh;
    }
    *levels = count;
    return out;
}

bool kb_gfx_texture(kb_gfx *g, const kb_gfx_texture_desc *desc, kr3d_texture_handle *out)
{
    kr3d_error e = {0};
    if (!g || !desc || !desc->rgba || !out || !desc->width || !desc->height) return false;
    bool decode = g->srgb_output;
    uint32_t levels = 1;
    uint32_t *chain = NULL;
    if (desc->mipmaps || decode) {
        if (desc->mipmaps) {
            chain = mip_chain(desc->rgba, desc->width, desc->height, &levels, decode);
        } else {
            chain = malloc((size_t)desc->width * desc->height * sizeof(uint32_t));
            if (chain)
                for (size_t i = 0; i < (size_t)desc->width * desc->height; ++i)
                    chain[i] = kb_gfx_srgb_to_linear_rgba(desc->rgba[i]);
        }
        if (!chain) return record(g, false, NULL, "texture memory");
    }
    kr3d_address address = desc->repeat ? KR3D_ADDRESS_REPEAT : KR3D_ADDRESS_CLAMP;
    kr3d_texture_desc td = {sizeof td, desc->width, desc->height, chain ? chain : desc->rgba,
                            desc->bilinear ? KR3D_FILTER_BILINEAR : KR3D_FILTER_NEAREST, address, address,
                            levels > 1 ? levels : 0, levels > 1 ? chain : NULL};
    bool ok = g->ops->texture(g->device, &td, out, &e);
    free(chain);
    return record(g, ok, &e, "texture");
}

bool kb_gfx_texture_update(kb_gfx *g, kr3d_texture_handle t, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                           const uint32_t *rgba)
{
    kr3d_error e = {0};
    if (!g || !rgba || !w || !h) return false;
    kr3d_texture_update_desc d = {sizeof d, x, y, w, h, rgba, 0};
    return record(g, g->ops->texture_update(g->device, t, &d, &e), &e, "texture update");
}

void kb_gfx_texture_destroy(kb_gfx *g, kr3d_texture_handle t)
{
    if (g && t) g->ops->texture_destroy(g->device, t);
}

bool kb_gfx_material(kb_gfx *g, kr3d_texture_handle texture, uint32_t rgba, uint32_t flags,
                     kr3d_alpha_mode alpha, float roughness, float specular, kr3d_material_handle *out)
{
    kr3d_error e = {0};
    if (!g || !out) return false;
    if (g->srgb_output) {
        rgba = kb_gfx_srgb_to_linear_rgba(rgba);
        /* A highlight added in linear space reads brighter after encoding. */
        specular *= 0.2f;
    }
    if (rgba == 0) rgba = 1u; /* kr3d treats 0 as "unset" (opaque white) */
    kr3d_material_desc d = {sizeof d, texture, rgba, flags, alpha, 0.5f, roughness, specular};
    return record(g, g->ops->material(g->device, &d, out, &e), &e, "material");
}

void kb_gfx_material_destroy(kb_gfx *g, kr3d_material_handle m)
{
    if (g && m) g->ops->material_destroy(g->device, m);
}

bool kb_gfx_begin(kb_gfx *g, const kb_gfx_frame *f)
{
    kr3d_error e = {0};
    if (!g || !f) return false;
    float ambient = f->ambient, directional = f->directional;
    uint32_t clear = f->clear_rgba;
    if (g->srgb_output) {
        /* Match end points of the gamma-space lighting curve:
           encode(decode(c) * l') == c * l for l at n.l = 0 and n.l = 1. */
        float lo = ambient, hi = ambient + directional;
        float lo_lin = powf(lo > 0 ? lo : 0, 2.2f), hi_lin = powf(hi > 0 ? hi : 0, 2.2f);
        ambient = lo_lin;
        directional = hi_lin - lo_lin;
        clear = kb_gfx_srgb_to_linear_rgba(clear);
    }
    kr3d_frame_desc d = {sizeof d, f->width, f->height, f->color, f->depth, clear, f->view, f->projection,
                         f->light_direction, ambient, directional};
    return record(g, g->ops->begin(g->device, &d, &e), &e, "frame begin");
}

bool kb_gfx_draw(kb_gfx *g, kr3d_mesh_handle mesh, kr3d_material_handle material, kr3d_mat4 model)
{
    kr3d_error e = {0};
    if (!g) return false;
    kr3d_draw_desc d = {sizeof d, mesh, material, model};
    return record(g, g->ops->draw(g->device, &d, &e), &e, "draw");
}

bool kb_gfx_end(kb_gfx *g, kr3d_frame_result *result)
{
    kr3d_error e = {0};
    kr3d_frame_result local = {.struct_size = sizeof local};
    if (!g) return false;
    if (!result) result = &local;
    result->struct_size = sizeof(*result);
    return record(g, g->ops->end(g->device, result, &e), &e, "frame end");
}
