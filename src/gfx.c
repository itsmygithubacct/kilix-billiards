#include "kb_gfx.h"
#include "kb_gfx_internal.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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

/* The software rasterizer is single-threaded, so the soft backend keeps one
 * kr3d device per worker and renders the frame as horizontal bands in
 * parallel.  Each band uses the full projection followed by an exact NDC
 * remap of its rows, and kr3d clips triangles to every band's frustum, so
 * the bands line up pixel for pixel. */

#define SOFT_MAX_BANDS 16u

typedef struct soft_band_job {
    struct soft_device *owner;
    unsigned index;
    bool ok;
    kr3d_frame_result result;
} soft_band_job;

#define SOFT_MAX_MESHES 64u

typedef struct soft_bounds {
    float c[3], r;
    bool valid;
} soft_bounds;

typedef struct soft_device {
    kr3d_device *dev[SOFT_MAX_BANDS];
    soft_bounds bounds[SOFT_MAX_MESHES + 1];
    unsigned count;
    kr3d_frame_desc frame;
    kr3d_draw_desc *draws;
    size_t draw_count, draw_cap;
    bool in_frame;
} soft_device;

static unsigned soft_thread_count(void)
{
    const char *env = getenv("KILIX_BILLIARDS_THREADS");
    long n = env && *env ? strtol(env, NULL, 10) : sysconf(_SC_NPROCESSORS_ONLN);
    if (n < 1) n = 1;
    if (n > 8) n = 8;
    return (unsigned)n;
}

static bool soft_mesh(void *d, const kr3d_mesh_desc *desc, kr3d_mesh_handle *out, kr3d_error *e)
{
    soft_device *s = d;
    for (unsigned i = 0; i < s->count; ++i) {
        kr3d_mesh_handle h = 0;
        if (!kr3d_mesh_create(s->dev[i], desc, &h, e)) return false;
        if (i == 0) *out = h;
        else if (h != *out) return false;
    }
    /* A bounding sphere lets each band skip meshes it cannot see. */
    if (*out <= SOFT_MAX_MESHES && desc->vertex_count) {
        float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f}, r2 = 0;
        for (size_t v = 0; v < desc->vertex_count; ++v)
            for (int k = 0; k < 3; ++k) {
                lo[k] = fminf(lo[k], desc->vertices[v].position[k]);
                hi[k] = fmaxf(hi[k], desc->vertices[v].position[k]);
            }
        soft_bounds *b = &s->bounds[*out];
        for (int k = 0; k < 3; ++k) b->c[k] = 0.5f * (lo[k] + hi[k]);
        for (size_t v = 0; v < desc->vertex_count; ++v) {
            float dx = desc->vertices[v].position[0] - b->c[0], dy = desc->vertices[v].position[1] - b->c[1],
                  dz = desc->vertices[v].position[2] - b->c[2];
            r2 = fmaxf(r2, dx * dx + dy * dy + dz * dz);
        }
        b->r = sqrtf(r2) * 1.0001f + 1e-6f;
        b->valid = true;
    }
    return true;
}

/* True when the mesh's bounding sphere lies wholly above or below the band
 * whose clip transform is `pv` (projection * view). */
static bool band_culls(const soft_device *s, const kr3d_draw_desc *dd, const kr3d_mat4 *pv)
{
    if (dd->mesh > SOFT_MAX_MESHES || !s->bounds[dd->mesh].valid) return false;
    const soft_bounds *b = &s->bounds[dd->mesh];
    const float *m = dd->model.m;
    float c[3], scale = 0;
    for (int k = 0; k < 3; ++k) c[k] = m[k] * b->c[0] + m[4 + k] * b->c[1] + m[8 + k] * b->c[2] + m[12 + k];
    for (int col = 0; col < 3; ++col)
        scale = fmaxf(scale, sqrtf(m[col * 4] * m[col * 4] + m[col * 4 + 1] * m[col * 4 + 1] +
                                   m[col * 4 + 2] * m[col * 4 + 2]));
    float r = b->r * scale;
    const float *p = pv->m;
    /* Rows of the clip transform (column-major storage). */
    float ya[4] = {p[1], p[5], p[9], p[13]}, wa[4] = {p[3], p[7], p[11], p[15]};
    for (int side = -1; side <= 1; side += 2) {
        /* Plane w + side*y >= 0 keeps the band. */
        float n[3] = {wa[0] + (float)side * ya[0], wa[1] + (float)side * ya[1], wa[2] + (float)side * ya[2]};
        float d = n[0] * c[0] + n[1] * c[1] + n[2] * c[2] + wa[3] + (float)side * ya[3];
        if (d < -r * sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2])) return true;
    }
    return false;
}
static bool soft_texture(void *d, const kr3d_texture_desc *desc, kr3d_texture_handle *out, kr3d_error *e)
{
    soft_device *s = d;
    for (unsigned i = 0; i < s->count; ++i) {
        kr3d_texture_handle h = 0;
        if (!kr3d_texture_create(s->dev[i], desc, &h, e)) return false;
        if (i == 0) *out = h;
        else if (h != *out) return false;
    }
    return true;
}
static bool soft_texture_update(void *d, kr3d_texture_handle h, const kr3d_texture_update_desc *desc,
                                kr3d_error *e)
{
    soft_device *s = d;
    for (unsigned i = 0; i < s->count; ++i)
        if (!kr3d_texture_update(s->dev[i], h, desc, e)) return false;
    return true;
}
static void soft_texture_destroy(void *d, kr3d_texture_handle h)
{
    soft_device *s = d;
    for (unsigned i = 0; i < s->count; ++i) kr3d_texture_destroy(s->dev[i], h);
}
static bool soft_material(void *d, const kr3d_material_desc *desc, kr3d_material_handle *out, kr3d_error *e)
{
    soft_device *s = d;
    for (unsigned i = 0; i < s->count; ++i) {
        kr3d_material_handle h = 0;
        if (!kr3d_material_create(s->dev[i], desc, &h, e)) return false;
        if (i == 0) *out = h;
        else if (h != *out) return false;
    }
    return true;
}
static void soft_material_destroy(void *d, kr3d_material_handle h)
{
    soft_device *s = d;
    for (unsigned i = 0; i < s->count; ++i) kr3d_material_destroy(s->dev[i], h);
}
static bool soft_begin(void *d, const kr3d_frame_desc *desc, kr3d_error *e)
{
    soft_device *s = d;
    (void)e;
    if (s->in_frame) return false;
    s->frame = *desc;
    s->draw_count = 0;
    s->in_frame = true;
    return true;
}
static bool soft_draw(void *d, const kr3d_draw_desc *desc, kr3d_error *e)
{
    soft_device *s = d;
    (void)e;
    if (!s->in_frame) return false;
    if (s->draw_count == s->draw_cap) {
        size_t cap = s->draw_cap ? s->draw_cap * 2 : 256;
        kr3d_draw_desc *p = realloc(s->draws, cap * sizeof *p);
        if (!p) return false;
        s->draws = p;
        s->draw_cap = cap;
    }
    s->draws[s->draw_count++] = *desc;
    return true;
}

static unsigned worker_count(const soft_device *s)
{
    unsigned n = s->count;
    /* Owned targets live inside one device; tiny frames are not worth it. */
    if (!s->frame.color || !s->frame.depth || s->frame.height < 64u) return 1;
    if (n > s->frame.height / 32u) n = s->frame.height / 32u;
    return n ? n : 1;
}

/* Bands are interleaved across workers so that busy and quiet parts of the
 * screen are shared evenly. */
static unsigned band_total(const soft_device *s, unsigned workers)
{
    if (workers <= 1) return 1;
    unsigned bands = workers * 3u;
    if (bands > s->frame.height / 8u) bands = s->frame.height / 8u;
    return bands < workers ? workers : bands;
}

static bool render_band(soft_device *s, kr3d_device *dev, unsigned band, unsigned bands, kr3d_frame_result *out)
{
    unsigned H = s->frame.height;
    unsigned y0 = (unsigned)((uint64_t)H * band / bands), y1 = (unsigned)((uint64_t)H * (band + 1) / bands);
    kr3d_frame_desc f = s->frame;
    kr3d_error e = {0};
    if (bands > 1) {
        /* Rows y0..y1 of the frame cover NDC y from top to bottom. */
        float top = 1.0f - 2.0f * (float)y0 / (float)H, bottom = 1.0f - 2.0f * (float)y1 / (float)H;
        float scale = 2.0f / (top - bottom), centre = 0.5f * (top + bottom);
        kr3d_mat4 remap = kr3d_mat4_identity();
        remap.m[5] = scale;
        remap.m[13] = -scale * centre;
        f.projection = kr3d_mat4_mul(remap, s->frame.projection);
        f.height = y1 - y0;
        f.color = s->frame.color + (size_t)y0 * f.width;
        f.depth = s->frame.depth + (size_t)y0 * f.width;
    }
    bool ok = kr3d_frame_begin(dev, &f, &e);
    kr3d_mat4 pv = kr3d_mat4_mul(f.projection, f.view);
    for (size_t i = 0; ok && i < s->draw_count; ++i)
        if (bands == 1 || !band_culls(s, &s->draws[i], &pv)) ok = kr3d_draw(dev, &s->draws[i], &e);
    kr3d_frame_result r = {.struct_size = sizeof r};
    if (!kr3d_frame_end(dev, &r, &e)) ok = false;
    if (ok) {
        out->submitted_triangles += r.submitted_triangles;
        out->rasterized_triangles += r.rasterized_triangles;
        out->shaded_pixels += r.shaded_pixels;
        if (bands == 1) {
            out->color = r.color;
            out->depth = r.depth;
        }
    }
    return ok;
}

static void *soft_worker(void *arg)
{
    soft_band_job *job = arg;
    soft_device *s = job->owner;
    unsigned workers = worker_count(s), bands = band_total(s, workers);
    job->ok = true;
    job->result = (kr3d_frame_result){.struct_size = sizeof job->result};
    for (unsigned b = job->index; b < bands; b += workers)
        if (!render_band(s, s->dev[job->index], b, bands, &job->result)) job->ok = false;
    return NULL;
}

static bool soft_end(void *d, kr3d_frame_result *r, kr3d_error *e)
{
    soft_device *s = d;
    soft_band_job jobs[SOFT_MAX_BANDS];
    pthread_t threads[SOFT_MAX_BANDS];
    bool started[SOFT_MAX_BANDS] = {false};
    unsigned n = worker_count(s);
    (void)e;
    if (!s->in_frame) return false;
    s->in_frame = false;
    for (unsigned i = 0; i < n; ++i) jobs[i] = (soft_band_job){s, i, false, {0}};
    for (unsigned i = 1; i < n; ++i) started[i] = pthread_create(&threads[i], NULL, soft_worker, &jobs[i]) == 0;
    (void)soft_worker(&jobs[0]);
    for (unsigned i = 1; i < n; ++i) {
        if (started[i]) (void)pthread_join(threads[i], NULL);
        else (void)soft_worker(&jobs[i]);
    }
    bool ok = true;
    kr3d_frame_result total = {.struct_size = sizeof total};
    for (unsigned i = 0; i < n; ++i) {
        ok = ok && jobs[i].ok;
        total.submitted_triangles += jobs[i].result.submitted_triangles;
        total.rasterized_triangles += jobs[i].result.rasterized_triangles;
        total.shaded_pixels += jobs[i].result.shaded_pixels;
    }
    total.color = n > 1 ? s->frame.color : jobs[0].result.color;
    total.depth = n > 1 ? s->frame.depth : jobs[0].result.depth;
    total.width = s->frame.width;
    total.height = s->frame.height;
    if (r) {
        size_t size = r->struct_size;
        if (size > sizeof total) size = sizeof total;
        memcpy(r, &total, size);
        r->struct_size = size;
    }
    return ok;
}

static void soft_destroy(void *d)
{
    soft_device *s = d;
    for (unsigned i = 0; i < s->count; ++i) kr3d_device_destroy(s->dev[i]);
    free(s->draws);
    free(s);
}

static const kb_gfx_ops soft_ops = {soft_mesh, soft_texture, soft_texture_update, soft_texture_destroy,
                                    soft_material, soft_material_destroy, soft_begin, soft_draw,
                                    soft_end, soft_destroy};

kb_gfx *kb_gfx_create_soft(unsigned max_width, unsigned max_height)
{
    kb_gfx *g = calloc(1, sizeof(*g));
    soft_device *s = calloc(1, sizeof *s);
    kr3d_error e = {0};
    if (!g || !s) {
        free(g);
        free(s);
        return NULL;
    }
    if (max_width < 2048u) max_width = 2048u;
    if (max_height < 2048u) max_height = 2048u;
    kr3d_device_desc desc = {sizeof desc, 64, 64, 128, max_width, max_height};
    unsigned want = soft_thread_count();
    for (unsigned i = 0; i < want; ++i) {
        if (!kr3d_device_create(&desc, &s->dev[i], &e)) break;
        ++s->count;
    }
    if (!s->count) {
        free(s);
        free(g);
        return NULL;
    }
    g->device = s;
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
