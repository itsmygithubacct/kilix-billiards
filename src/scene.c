#include "kb_scene.h"

#include "kb_ball_texture.h"
#include "kb_paths.h"
#include "kb_table.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI_F 3.14159265358979323846f
#define BALL_TEX_W 256u
#define BALL_TEX_H 128u
#define GLOW_LEVELS 6
#define RING_VARIANTS 3

/* Table dressing dimensions (meters). Playing-surface extents come from the
 * physics profile; these only shape the furniture around it. */
#define CUSHION_W 0.045f
#define RAIL_W 0.125f
#define RAIL_Z 0.047f
#define BEVEL 0.012f
#define APRON_Z (-0.17f)
#define BODY_Z (-0.36f)
#define FLOOR_Z (-0.79f)
#define CORNER_HOLE_OFFSET 0.02f
#define SIDE_HOLE_OFFSET 0.022f

typedef struct v3 { float x, y, z; } v3;

static v3 v3_make(float x, float y, float z) { return (v3){x, y, z}; }
static v3 v3_add(v3 a, v3 b) { return (v3){a.x + b.x, a.y + b.y, a.z + b.z}; }
static v3 v3_sub(v3 a, v3 b) { return (v3){a.x - b.x, a.y - b.y, a.z - b.z}; }
static v3 v3_scale(v3 a, float s) { return (v3){a.x * s, a.y * s, a.z * s}; }
static float v3_dot(v3 a, v3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static v3 v3_cross(v3 a, v3 b) { return (v3){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static v3 v3_norm(v3 a)
{
    float l = sqrtf(v3_dot(a, a));
    return l > 1e-9f ? v3_scale(a, 1.0f / l) : v3_make(0, 0, 1);
}

/* --- mesh builder ------------------------------------------------------ */

typedef struct mesh_builder {
    kr3d_vertex *v;
    uint32_t *i;
    size_t nv, ni, cv, ci;
    bool failed;
} mesh_builder;

static void mb_free(mesh_builder *b)
{
    free(b->v);
    free(b->i);
    memset(b, 0, sizeof(*b));
}

static uint32_t mb_vertex(mesh_builder *b, v3 p, v3 n, float u, float v, uint32_t color)
{
    if (b->failed) return 0;
    if (b->nv == b->cv) {
        size_t cap = b->cv ? b->cv * 2 : 256;
        kr3d_vertex *nvp = realloc(b->v, cap * sizeof(*nvp));
        if (!nvp) {
            b->failed = true;
            return 0;
        }
        b->v = nvp;
        b->cv = cap;
    }
    b->v[b->nv] = (kr3d_vertex){{p.x, p.y, p.z}, {n.x, n.y, n.z}, {u, v}, color};
    return (uint32_t)b->nv++;
}

static void mb_index(mesh_builder *b, uint32_t a)
{
    if (b->failed) return;
    if (b->ni == b->ci) {
        size_t cap = b->ci ? b->ci * 2 : 512;
        uint32_t *nip = realloc(b->i, cap * sizeof(*nip));
        if (!nip) {
            b->failed = true;
            return;
        }
        b->i = nip;
        b->ci = cap;
    }
    b->i[b->ni++] = a;
}

/* Adds a triangle and fixes its winding so the face looks along `facing`. */
static void mb_tri(mesh_builder *b, uint32_t a, uint32_t c1, uint32_t c2, v3 facing)
{
    if (b->failed) return;
    const float *pa = b->v[a].position, *pb = b->v[c1].position, *pc = b->v[c2].position;
    v3 e1 = v3_make(pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2]);
    v3 e2 = v3_make(pc[0] - pa[0], pc[1] - pa[1], pc[2] - pa[2]);
    if (v3_dot(v3_cross(e1, e2), facing) < 0) {
        uint32_t t = c1;
        c1 = c2;
        c2 = t;
    }
    mb_index(b, a);
    mb_index(b, c1);
    mb_index(b, c2);
}

static void mb_quad(mesh_builder *b, v3 p0, v3 p1, v3 p2, v3 p3, v3 n, const float uv[8], uint32_t color)
{
    uint32_t a = mb_vertex(b, p0, n, uv[0], uv[1], color);
    uint32_t c = mb_vertex(b, p1, n, uv[2], uv[3], color);
    uint32_t d = mb_vertex(b, p2, n, uv[4], uv[5], color);
    uint32_t e = mb_vertex(b, p3, n, uv[6], uv[7], color);
    mb_tri(b, a, c, d, n);
    mb_tri(b, a, d, e, n);
}

static uint32_t gray(float f)
{
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    unsigned g = (unsigned)(f * 255.0f + 0.5f);
    return kb_rgb(g, g, g);
}

/* Axis-aligned box with world-scaled UVs (texture repeats every uv_scale m). */
static void mb_box(mesh_builder *b, v3 lo, v3 hi, float uv_scale, uint32_t color, bool skip_bottom)
{
    float s = 1.0f / uv_scale;
    v3 c[8];
    for (int k = 0; k < 8; ++k)
        c[k] = v3_make(k & 1 ? hi.x : lo.x, k & 2 ? hi.y : lo.y, k & 4 ? hi.z : lo.z);
    float dx = (hi.x - lo.x) * s, dy = (hi.y - lo.y) * s, dz = (hi.z - lo.z) * s;
    float ux = lo.x * s, uy = lo.y * s;
    const float top[8] = {ux, uy, ux + dx, uy, ux + dx, uy + dy, ux, uy + dy};
    const float sx[8] = {ux, 0, ux + dx, 0, ux + dx, dz, ux, dz};
    const float sy[8] = {uy, 0, uy + dy, 0, uy + dy, dz, uy, dz};
    mb_quad(b, c[4], c[5], c[7], c[6], v3_make(0, 0, 1), top, color);
    if (!skip_bottom) mb_quad(b, c[0], c[1], c[3], c[2], v3_make(0, 0, -1), top, color);
    mb_quad(b, c[0], c[1], c[5], c[4], v3_make(0, -1, 0), sx, color);
    mb_quad(b, c[2], c[3], c[7], c[6], v3_make(0, 1, 0), sx, color);
    mb_quad(b, c[0], c[2], c[6], c[4], v3_make(-1, 0, 0), sy, color);
    mb_quad(b, c[1], c[3], c[7], c[5], v3_make(1, 0, 0), sy, color);
}

/* --- scene ------------------------------------------------------------- */

typedef struct gpu_mesh {
    kr3d_mesh_handle handle;
    bool ready;
} gpu_mesh;

struct kb_scene {
    kb_gfx *gfx;
    kb_physics_profile profile;
    float W, L, r;
    float corner_hole, side_hole;
    v3 hole_center[KB_POCKET_COUNT];
    float hole_radius[KB_POCKET_COUNT];
    gpu_mesh cloth, cushions, rails, body, pockets, rims, sights, floor, room, sphere, blob, cue,
        quad, line_quad, disc, rings[RING_VARIANTS], screen_quad;
    kr3d_texture_handle tex_felt, tex_wood, tex_cue, tex_room, tex_floor, tex_blob, tex_ball[16],
        tex_overlay;
    kr3d_material_handle m_cloth, m_cushion, m_wood, m_body, m_pocket, m_rim, m_sight, m_floor, m_room,
        m_ball[16], m_shadow, m_cue, m_ghost, m_overlay, m_spot, m_colors[KB_SCENE_COLOR_COUNT],
        m_glow[GLOW_LEVELS];
    uint32_t cloth_rgb;
    float felt_gain;
    int art_loaded;
    /* GL overlay upload state. */
    uint32_t *overlay_shadow;
    unsigned overlay_w, overlay_h;
    char error[160];
};

static bool fail(kb_scene *s, const char *what)
{
    if (s) (void)snprintf(s->error, sizeof s->error, "%s (%s)", what, kb_gfx_error(s->gfx));
    return false;
}

const char *kb_scene_error(const kb_scene *s) { return s ? s->error : "no scene"; }
int kb_scene_art_loaded(const kb_scene *s) { return s ? s->art_loaded : 0; }

static bool upload(kb_scene *s, mesh_builder *b, gpu_mesh *out, const char *what)
{
    if (b->failed || !b->ni) {
        mb_free(b);
        return fail(s, what);
    }
    kr3d_mesh_desc d = {sizeof d, b->v, b->nv, b->i, b->ni};
    bool ok = kb_gfx_mesh(s->gfx, &d, &out->handle);
    mb_free(b);
    out->ready = ok;
    return ok || fail(s, what);
}

/* Rail-local frame: world = origin + t * along + d * out. */
typedef struct rail_frame {
    v3 origin, along, out;
    float length;
    bool start_corner, end_corner;
} rail_frame;

static v3 rail_point(const rail_frame *f, float t, float d, float z)
{
    v3 p = v3_add(f->origin, v3_add(v3_scale(f->along, t), v3_scale(f->out, d)));
    p.z = z;
    return p;
}

static void rail_frames(const kb_scene *s, rail_frame frames[6])
{
    float W = s->W, L = s->L;
    frames[0] = (rail_frame){v3_make(-W, -L, 0), v3_make(0, 1, 0), v3_make(-1, 0, 0), L, true, false};
    frames[1] = (rail_frame){v3_make(-W, 0, 0), v3_make(0, 1, 0), v3_make(-1, 0, 0), L, false, true};
    frames[2] = (rail_frame){v3_make(W, -L, 0), v3_make(0, 1, 0), v3_make(1, 0, 0), L, true, false};
    frames[3] = (rail_frame){v3_make(W, 0, 0), v3_make(0, 1, 0), v3_make(1, 0, 0), L, false, true};
    frames[4] = (rail_frame){v3_make(-W, -L, 0), v3_make(1, 0, 0), v3_make(0, -1, 0), 2 * W, true, true};
    frames[5] = (rail_frame){v3_make(-W, L, 0), v3_make(1, 0, 0), v3_make(0, 1, 0), 2 * W, true, true};
}

typedef struct hole_local {
    float ht, hd, radius; /* hole center in rail-local coordinates */
    float cut_t, cut_d;   /* unit direction of the end cut line */
} hole_local;

static hole_local rail_hole(const kb_scene *s, const rail_frame *f, bool at_end)
{
    bool corner = at_end ? f->end_corner : f->start_corner;
    float t = at_end ? f->length : 0.0f, sign = at_end ? 1.0f : -1.0f;
    hole_local h;
    if (corner) {
        h.ht = t + sign * CORNER_HOLE_OFFSET;
        h.hd = CORNER_HOLE_OFFSET;
        h.radius = s->corner_hole;
        h.cut_t = sign * 0.70710678f;
        h.cut_d = 0.70710678f;
    } else {
        h.ht = t;
        h.hd = SIDE_HOLE_OFFSET;
        h.radius = s->side_hole;
        h.cut_t = 0;
        h.cut_d = 1;
    }
    return h;
}

static void build_rail_tops(kb_scene *s, mesh_builder *b)
{
    rail_frame frames[6];
    rail_frames(s, frames);
    const float inner = CUSHION_W, outer = CUSHION_W + RAIL_W - BEVEL;
    for (int k = 0; k < 6; ++k) {
        const rail_frame *f = &frames[k];
        hole_local h0 = rail_hole(s, f, false), h1 = rail_hole(s, f, true);
        float in_t[64], in_d[64], out_t[64];
        int n = 0;
        const int arc_steps = 10;
        /* Start arc: from cut point around to the inner line. */
        float a_cut0 = atan2f(h0.cut_d, h0.cut_t);
        float dt0 = sqrtf(fmaxf(0, h0.radius * h0.radius - (inner - h0.hd) * (inner - h0.hd)));
        float a_in0 = atan2f(inner - h0.hd, dt0);
        float o_cut0 = (outer - h0.hd) / h0.cut_d;
        float outer_t0 = h0.ht + h0.cut_t * o_cut0;
        for (int i = 0; i <= arc_steps; ++i) {
            float a = a_cut0 + (a_in0 - a_cut0) * (float)i / (float)arc_steps;
            in_t[n] = h0.ht + h0.radius * cosf(a);
            in_d[n] = h0.hd + h0.radius * sinf(a);
            float proj = h0.ht + dt0;
            out_t[n] = outer_t0 + (proj - outer_t0) * (float)i / (float)arc_steps;
            ++n;
        }
        /* End arc: from the inner line around to the end cut point. */
        float a_cut1 = atan2f(h1.cut_d, h1.cut_t);
        float dt1 = sqrtf(fmaxf(0, h1.radius * h1.radius - (inner - h1.hd) * (inner - h1.hd)));
        float a_in1 = atan2f(inner - h1.hd, -dt1);
        float o_cut1 = (outer - h1.hd) / h1.cut_d;
        float outer_t1 = h1.ht + h1.cut_t * o_cut1;
        for (int i = 0; i <= arc_steps; ++i) {
            float a = a_in1 + (a_cut1 - a_in1) * (float)i / (float)arc_steps;
            in_t[n] = h1.ht + h1.radius * cosf(a);
            in_d[n] = h1.hd + h1.radius * sinf(a);
            float proj = h1.ht - dt1;
            out_t[n] = proj + (outer_t1 - proj) * (float)i / (float)arc_steps;
            ++n;
        }
        v3 up = v3_make(0, 0, 1);
        for (int i = 0; i + 1 < n; ++i) {
            v3 p0 = rail_point(f, in_t[i], in_d[i], RAIL_Z), p1 = rail_point(f, out_t[i], outer, RAIL_Z);
            v3 p2 = rail_point(f, out_t[i + 1], outer, RAIL_Z), p3 = rail_point(f, in_t[i + 1], in_d[i + 1], RAIL_Z);
            /* Wood grain runs along the rail. */
            float uv[8] = {in_t[i] / 0.9f, in_d[i] / 0.22f, out_t[i] / 0.9f, outer / 0.22f,
                           out_t[i + 1] / 0.9f, outer / 0.22f, in_t[i + 1] / 0.9f, in_d[i + 1] / 0.22f};
            mb_quad(b, p0, p1, p2, p3, up, uv, gray(1.0f));
        }
    }
    /* Outer bevel and apron around the whole table. */
    float ex = s->W + CUSHION_W + RAIL_W, ey = s->L + CUSHION_W + RAIL_W;
    v3 top[4] = {v3_make(-ex + BEVEL, -ey + BEVEL, RAIL_Z), v3_make(ex - BEVEL, -ey + BEVEL, RAIL_Z),
                 v3_make(ex - BEVEL, ey - BEVEL, RAIL_Z), v3_make(-ex + BEVEL, ey - BEVEL, RAIL_Z)};
    v3 mid[4] = {v3_make(-ex, -ey, RAIL_Z - BEVEL), v3_make(ex, -ey, RAIL_Z - BEVEL),
                 v3_make(ex, ey, RAIL_Z - BEVEL), v3_make(-ex, ey, RAIL_Z - BEVEL)};
    v3 bot[4] = {v3_make(-ex, -ey, APRON_Z), v3_make(ex, -ey, APRON_Z), v3_make(ex, ey, APRON_Z),
                 v3_make(-ex, ey, APRON_Z)};
    for (int k = 0; k < 4; ++k) {
        int j = (k + 1) % 4;
        v3 edge = v3_sub(mid[j], mid[k]);
        v3 outward = v3_norm(v3_make(edge.y, -edge.x, 0));
        float len = sqrtf(v3_dot(edge, edge)) / 0.9f;
        v3 bevel_n = v3_norm(v3_add(outward, v3_make(0, 0, 1)));
        float uvb[8] = {0, 0, len, 0, len, 0.08f, 0, 0.08f};
        mb_quad(b, top[k], top[j], mid[j], mid[k], bevel_n, uvb, gray(0.92f));
        float uva[8] = {0, 0.1f, len, 0.1f, len, 1.0f, 0, 1.0f};
        mb_quad(b, mid[k], mid[j], bot[j], bot[k], outward, uva, gray(0.78f));
    }
}

static void build_body(kb_scene *s, mesh_builder *b)
{
    float ex = s->W + CUSHION_W + RAIL_W, ey = s->L + CUSHION_W + RAIL_W;
    mb_box(b, v3_make(-ex + 0.035f, -ey + 0.035f, BODY_Z), v3_make(ex - 0.035f, ey - 0.035f, APRON_Z), 0.9f,
           gray(0.62f), false);
    /* Six turned legs (square posts with a wider foot). */
    for (int i = 0; i < 6; ++i) {
        float lx = (i & 1) ? ex - 0.16f : -ex + 0.16f;
        float ly = (i / 2 == 0) ? -ey + 0.18f : (i / 2 == 1 ? 0.0f : ey - 0.18f);
        mb_box(b, v3_make(lx - 0.07f, ly - 0.07f, FLOOR_Z + 0.06f), v3_make(lx + 0.07f, ly + 0.07f, BODY_Z), 0.9f,
               gray(0.55f), true);
        mb_box(b, v3_make(lx - 0.095f, ly - 0.095f, FLOOR_Z), v3_make(lx + 0.095f, ly + 0.095f, FLOOR_Z + 0.06f),
               0.9f, gray(0.5f), true);
    }
}

static void build_cushions(kb_scene *s, mesh_builder *b)
{
    rail_frame frames[6];
    rail_frames(s, frames);
    /* Cross-section (d outward from the nose, z up). */
    static const float prof_d[] = {0.006f, 0.0f, 0.004f, CUSHION_W};
    static const float prof_z[] = {0.0f, 0.031f, 0.037f, 0.043f};
    const int np = 4;
    float pr = (float)s->profile.pocket_radius;
    float corner_gap = pr * (float)KB_TABLE_V1_CORNER_GAP_SCALE, side_gap = pr * (float)KB_TABLE_V1_SIDE_GAP_SCALE;
    for (int k = 0; k < 6; ++k) {
        const rail_frame *f = &frames[k];
        float t0 = f->start_corner ? corner_gap : side_gap;
        float t1 = f->length - (f->end_corner ? corner_gap : side_gap);
        /* Facings angle back toward the pocket (wider throat at the rail). */
        float j0 = f->start_corner ? 0.55f * CUSHION_W : 0.2f * CUSHION_W;
        float j1 = f->end_corner ? 0.55f * CUSHION_W : 0.2f * CUSHION_W;
        v3 pa[4], pb[4];
        for (int i = 0; i < np; ++i) {
            float frac = prof_d[i] / CUSHION_W;
            pa[i] = rail_point(f, t0 - j0 * frac, prof_d[i], prof_z[i]);
            pb[i] = rail_point(f, t1 + j1 * frac, prof_d[i], prof_z[i]);
        }
        float len = t1 - t0;
        float v_at = 0;
        for (int i = 0; i + 1 < np; ++i) {
            float dd = prof_d[i + 1] - prof_d[i], dz = prof_z[i + 1] - prof_z[i];
            v3 n = v3_norm(v3_add(v3_scale(f->out, -dz), v3_make(0, 0, dd)));
            float seg = sqrtf(dd * dd + dz * dz) / 0.32f;
            float uv[8] = {t0 / 0.32f, v_at, (t0 + len) / 0.32f, v_at, (t0 + len) / 0.32f, v_at + seg, t0 / 0.32f,
                           v_at + seg};
            uint32_t shade = gray(i == 0 ? 0.78f : 0.9f);
            mb_quad(b, pa[i], pb[i], pb[i + 1], pa[i + 1], n, uv, shade);
            v_at += seg;
        }
        /* End caps (facings), a fan over the closed profile. */
        for (int end = 0; end < 2; ++end) {
            v3 *p = end ? pb : pa;
            float tback = end ? t1 + j1 : t0 - j0;
            v3 back_floor = rail_point(f, tback, CUSHION_W, 0.0f);
            v3 facing = v3_scale(f->along, end ? 1.0f : -1.0f);
            facing = v3_norm(v3_add(facing, v3_scale(f->out, -0.4f)));
            uint32_t base = mb_vertex(b, back_floor, facing, 0, 0, gray(0.8f));
            uint32_t idx[4];
            for (int i = 0; i < np; ++i)
                idx[i] = mb_vertex(b, p[i], facing, prof_d[i] / 0.32f, prof_z[i] / 0.32f, gray(0.8f));
            for (int i = 0; i + 1 < np; ++i) mb_tri(b, base, idx[i], idx[i + 1], facing);
        }
    }
}

static float lamp(float x, float y, float W, float L)
{
    float fx = x / (W + 0.1f), fy = y / (L + 0.1f);
    float f = 1.0f - 0.16f * fy * fy - 0.20f * fx * fx;
    return f < 0.6f ? 0.6f : f;
}

static void build_cloth(kb_scene *s, mesh_builder *b)
{
    const int nx = 16, ny = 32;
    float x0 = -s->W - CUSHION_W, x1 = s->W + CUSHION_W, y0 = -s->L - CUSHION_W, y1 = s->L + CUSHION_W;
    v3 up = v3_make(0, 0, 1);
    uint32_t base = (uint32_t)b->nv;
    for (int j = 0; j <= ny; ++j)
        for (int i = 0; i <= nx; ++i) {
            float x = x0 + (x1 - x0) * (float)i / (float)nx, y = y0 + (y1 - y0) * (float)j / (float)ny;
            (void)mb_vertex(b, v3_make(x, y, 0), up, x / 0.32f, y / 0.32f, gray(lamp(x, y, s->W, s->L)));
        }
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < nx; ++i) {
            uint32_t a = base + (uint32_t)(j * (nx + 1) + i);
            mb_tri(b, a, a + 1, a + (uint32_t)nx + 2, up);
            mb_tri(b, a, a + (uint32_t)nx + 2, a + (uint32_t)nx + 1, up);
        }
}

/* Black pocket wells (only where the rail is cut away) and leather rims. */
static bool outside_play(const kb_scene *s, float x, float y)
{
    return fabsf(x) > s->W + CUSHION_W - 0.001f || fabsf(y) > s->L + CUSHION_W - 0.001f;
}

static void build_pockets(kb_scene *s, mesh_builder *holes, mesh_builder *rims)
{
    const int seg = 40;
    for (unsigned p = 0; p < KB_POCKET_COUNT; ++p) {
        v3 c = s->hole_center[p];
        float rad = s->hole_radius[p];
        /* Floor of the hole, just above the cloth. */
        uint32_t center = mb_vertex(holes, v3_make(c.x, c.y, 0.0006f), v3_make(0, 0, 1), 0, 0, gray(1));
        uint32_t prev = 0;
        for (int i = 0; i <= seg; ++i) {
            float a = 2 * PI_F * (float)i / (float)seg;
            uint32_t at = mb_vertex(holes, v3_make(c.x + rad * cosf(a), c.y + rad * sinf(a), 0.0006f),
                                    v3_make(0, 0, 1), 0, 0, gray(1));
            if (i) mb_tri(holes, center, prev, at, v3_make(0, 0, 1));
            prev = at;
        }
        /* Inner wall and rim over the rail. */
        for (int i = 0; i < seg; ++i) {
            float a0 = 2 * PI_F * (float)i / (float)seg, a1 = 2 * PI_F * (float)(i + 1) / (float)seg;
            float am = 0.5f * (a0 + a1);
            if (!outside_play(s, c.x + rad * cosf(am), c.y + rad * sinf(am))) continue;
            v3 q0 = v3_make(c.x + rad * cosf(a0), c.y + rad * sinf(a0), 0);
            v3 q1 = v3_make(c.x + rad * cosf(a1), c.y + rad * sinf(a1), 0);
            v3 inward = v3_make(-cosf(am), -sinf(am), 0);
            float uv[8] = {0};
            mb_quad(holes, q0, q1, v3_make(q1.x, q1.y, RAIL_Z + 0.0005f), v3_make(q0.x, q0.y, RAIL_Z + 0.0005f),
                    inward, uv, gray(1));
            float ro = rad + 0.014f;
            v3 r0 = v3_make(c.x + ro * cosf(a0), c.y + ro * sinf(a0), RAIL_Z + 0.0008f);
            v3 r1 = v3_make(c.x + ro * cosf(a1), c.y + ro * sinf(a1), RAIL_Z + 0.0008f);
            v3 i0 = v3_make(q0.x, q0.y, RAIL_Z + 0.0008f), i1 = v3_make(q1.x, q1.y, RAIL_Z + 0.0008f);
            mb_quad(rims, i0, r0, r1, i1, v3_make(0, 0, 1), uv, gray(1));
        }
    }
}

static void build_sights(kb_scene *s, mesh_builder *b)
{
    float mid = CUSHION_W + (RAIL_W - BEVEL) * 0.5f;
    float W = s->W, L = s->L, size = 0.0075f;
    float pos[18][2];
    int n = 0;
    for (int k = 1; k <= 3; ++k) {
        float y = L * (float)k / 4.0f;
        pos[n][0] = -W - mid; pos[n++][1] = y;
        pos[n][0] = -W - mid; pos[n++][1] = -y;
        pos[n][0] = W + mid; pos[n++][1] = y;
        pos[n][0] = W + mid; pos[n++][1] = -y;
    }
    for (int k = -1; k <= 1; ++k) {
        float x = W * (float)k / 2.0f;
        pos[n][0] = x; pos[n++][1] = -L - mid;
        pos[n][0] = x; pos[n++][1] = L + mid;
    }
    v3 up = v3_make(0, 0, 1);
    float uv[8] = {0};
    for (int i = 0; i < n; ++i) {
        float x = pos[i][0], y = pos[i][1], z = RAIL_Z + 0.0009f;
        bool along_y = fabsf(x) > W;
        float a = along_y ? size * 1.6f : size, bb = along_y ? size : size * 1.6f;
        mb_quad(b, v3_make(x - a, y, z), v3_make(x, y - bb, z), v3_make(x + a, y, z), v3_make(x, y + bb, z), up, uv,
                gray(1));
    }
}

static void build_floor(kb_scene *s, mesh_builder *b)
{
    const int n = 24;
    const float half = 6.0f;
    v3 up = v3_make(0, 0, 1);
    uint32_t base = (uint32_t)b->nv;
    float ex = s->W + CUSHION_W + RAIL_W, ey = s->L + CUSHION_W + RAIL_W;
    for (int j = 0; j <= n; ++j)
        for (int i = 0; i <= n; ++i) {
            float x = -half + 2 * half * (float)i / (float)n, y = -half + 2 * half * (float)j / (float)n;
            float d = sqrtf(x * x * 1.4f + y * y * 0.6f);
            float f = 0.85f - d * 0.11f;
            /* Contact shadow under the table. */
            float sx = fmaxf(0, fabsf(x) - ex * 0.6f), sy = fmaxf(0, fabsf(y) - ey * 0.75f);
            float occ = 0.45f + 0.55f * fminf(1.0f, sqrtf(sx * sx + sy * sy) / 0.9f);
            (void)mb_vertex(b, v3_make(x, y, FLOOR_Z), up, x / 0.8f, y / 0.8f, gray(fmaxf(0.18f, f) * occ));
        }
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            uint32_t a = base + (uint32_t)(j * (n + 1) + i);
            mb_tri(b, a, a + 1, a + (uint32_t)n + 2, up);
            mb_tri(b, a, a + (uint32_t)n + 2, a + (uint32_t)n + 1, up);
        }
}

static void build_room(mesh_builder *b, bool textured)
{
    const int seg = 64, rows = 6;
    const float radius = 5.2f, z0 = FLOOR_Z, z1 = 3.0f;
    uint32_t base = (uint32_t)b->nv;
    for (int j = 0; j <= rows; ++j)
        for (int i = 0; i <= seg; ++i) {
            float a = 2 * PI_F * (float)i / (float)seg, t = (float)j / (float)rows;
            float z = z0 + (z1 - z0) * t;
            uint32_t col = textured ? gray(1) : kb_color_mix(kb_rgb(46, 32, 26), kb_rgb(10, 10, 14), t);
            (void)mb_vertex(b, v3_make(radius * cosf(a), radius * sinf(a), z), v3_make(-cosf(a), -sinf(a), 0),
                            (float)i / (float)seg * 2.0f, 1.0f - t, col);
        }
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < seg; ++i) {
            uint32_t a = base + (uint32_t)(j * (seg + 1) + i);
            float ang = 2 * PI_F * ((float)i + 0.5f) / (float)seg;
            v3 inward = v3_make(-cosf(ang), -sinf(ang), 0);
            mb_tri(b, a, a + 1, a + (uint32_t)seg + 2, inward);
            mb_tri(b, a, a + (uint32_t)seg + 2, a + (uint32_t)seg + 1, inward);
        }
}

static void build_sphere(mesh_builder *b, int slices, int stacks)
{
    for (int st = 0; st <= stacks; ++st) {
        float tv = (float)st / (float)stacks, phi = tv * PI_F;
        for (int sl = 0; sl <= slices; ++sl) {
            float u = (float)sl / (float)slices, th = u * 2 * PI_F;
            v3 p = v3_make(sinf(phi) * cosf(th), sinf(phi) * sinf(th), cosf(phi));
            (void)mb_vertex(b, p, p, u, tv, gray(1));
        }
    }
    for (int st = 0; st < stacks; ++st)
        for (int sl = 0; sl < slices; ++sl) {
            uint32_t a = (uint32_t)(st * (slices + 1) + sl), c = a + (uint32_t)slices + 1u;
            const float *pa = b->v[a].position;
            v3 out = v3_make(pa[0], pa[1], pa[2]);
            if (st == 0) out = v3_make(0, 0, 1);
            if (st == stacks - 1) out = v3_make(0, 0, -1);
            if (st != 0) mb_tri(b, a, c, a + 1, out);
            if (st != stacks - 1) mb_tri(b, a + 1, c, c + 1, out);
        }
}

static void build_disc(mesh_builder *b, float inner, int seg)
{
    v3 up = v3_make(0, 0, 1);
    if (inner <= 0) {
        uint32_t c = mb_vertex(b, v3_make(0, 0, 0), up, 0.5f, 0.5f, gray(1));
        uint32_t prev = 0;
        for (int i = 0; i <= seg; ++i) {
            float a = 2 * PI_F * (float)i / (float)seg;
            uint32_t at = mb_vertex(b, v3_make(cosf(a), sinf(a), 0), up, 0.5f + 0.5f * cosf(a), 0.5f + 0.5f * sinf(a),
                                    gray(1));
            if (i) mb_tri(b, c, prev, at, up);
            prev = at;
        }
        return;
    }
    for (int i = 0; i < seg; ++i) {
        float a0 = 2 * PI_F * (float)i / (float)seg, a1 = 2 * PI_F * (float)(i + 1) / (float)seg;
        float uv[8] = {0};
        mb_quad(b, v3_make(inner * cosf(a0), inner * sinf(a0), 0), v3_make(cosf(a0), sinf(a0), 0),
                v3_make(cosf(a1), sinf(a1), 0), v3_make(inner * cosf(a1), inner * sinf(a1), 0), up, uv, gray(1));
    }
}

static void build_cue(mesh_builder *b)
{
    const int seg = 18, rings = 24;
    const float len = 1.47f, r_tip = 0.0062f, r_butt = 0.0148f;
    for (int j = 0; j <= rings; ++j) {
        float t = (float)j / (float)rings, x = t * len;
        /* Pro taper: thin over the front third, then a steady swell. */
        float k = t < 0.35f ? t / 0.35f * 0.25f : 0.25f + (t - 0.35f) / 0.65f * 0.75f;
        float rad = r_tip + (r_butt - r_tip) * k;
        for (int i = 0; i <= seg; ++i) {
            float a = 2 * PI_F * (float)i / (float)seg;
            v3 n = v3_make(0, cosf(a), sinf(a));
            (void)mb_vertex(b, v3_make(x, rad * cosf(a), rad * sinf(a)), n, 1.0f - t, (float)i / (float)seg, gray(1));
        }
    }
    for (int j = 0; j < rings; ++j)
        for (int i = 0; i < seg; ++i) {
            uint32_t a = (uint32_t)(j * (seg + 1) + i), c = a + (uint32_t)seg + 1u;
            const float *pa = b->v[a].position;
            v3 out = v3_make(0, pa[1], pa[2]);
            mb_tri(b, a, c, a + 1, out);
            mb_tri(b, a + 1, c, c + 1, out);
        }
    /* End caps. */
    for (int end = 0; end < 2; ++end) {
        float x = end ? len : 0.0f, rad = end ? r_butt : r_tip;
        v3 n = v3_make(end ? 1.0f : -1.0f, 0, 0);
        uint32_t c = mb_vertex(b, v3_make(x, 0, 0), n, end ? 0.0f : 1.0f, 0.5f, gray(1));
        uint32_t prev = 0;
        for (int i = 0; i <= seg; ++i) {
            float a = 2 * PI_F * (float)i / (float)seg;
            uint32_t at = mb_vertex(b, v3_make(x, rad * cosf(a), rad * sinf(a)), n, end ? 0.0f : 1.0f, 0.5f, gray(1));
            if (i) mb_tri(b, c, prev, at, n);
            prev = at;
        }
    }
}

static void build_quad(mesh_builder *b, float x0, float x1, float y0, float y1)
{
    float uv[8] = {0, 1, 1, 1, 1, 0, 0, 0};
    mb_quad(b, v3_make(x0, y0, 0), v3_make(x1, y0, 0), v3_make(x1, y1, 0), v3_make(x0, y1, 0), v3_make(0, 0, 1), uv,
            gray(1));
}

/* --- textures ---------------------------------------------------------- */

static uint32_t hash32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

static float value_noise(float x, float y, uint32_t seed, int period)
{
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - (float)xi, fy = y - (float)yi;
    float sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
    float c[4];
    for (int k = 0; k < 4; ++k) {
        int px = (xi + (k & 1)) % period, py = (yi + (k >> 1)) % period;
        if (px < 0) px += period;
        if (py < 0) py += period;
        c[k] = (float)(hash32((uint32_t)px * 73856093u ^ (uint32_t)py * 19349663u ^ seed) & 0xffffu) / 65535.0f;
    }
    return (c[0] * (1 - sx) + c[1] * sx) * (1 - sy) + (c[2] * (1 - sx) + c[3] * sx) * sy;
}

static bool load_art(kb_scene *s, const char *name, kb_image *img)
{
    char path[4096], rel[128];
    (void)snprintf(rel, sizeof rel, "assets/graphics/%s", name);
    if (!kb_data_path(rel, path, sizeof path)) return false;
    if (!kb_image_load_png(path, img)) return false;
    ++s->art_loaded;
    return true;
}

static bool make_texture(kb_scene *s, const uint32_t *px, uint32_t w, uint32_t h, bool repeat, bool mips,
                         kr3d_texture_handle *out)
{
    kb_gfx_texture_desc d = {w, h, px, repeat, true, mips};
    return kb_gfx_texture(s->gfx, &d, out) || fail(s, "texture upload");
}

static bool felt_texture(kb_scene *s)
{
    kb_image img = {0};
    bool ok;
    if (load_art(s, "felt.png", &img)) {
        /* Normalize so the cloth tint controls the final brightness. */
        double sum = 0;
        size_t n = (size_t)img.width * (size_t)img.height;
        for (size_t i = 0; i < n; ++i) {
            uint32_t c = img.px[i];
            sum += ((double)(c & 255u) + (double)((c >> 8u) & 255u) + (double)((c >> 16u) & 255u)) / 3.0;
        }
        double mean = sum / (double)n, gain = mean > 1 ? 232.0 / mean : 1.0;
        for (size_t i = 0; i < n; ++i) {
            uint32_t c = img.px[i];
            unsigned v[3];
            for (unsigned k = 0; k < 3; ++k) {
                double x = (double)((c >> (k * 8u)) & 255u) * gain;
                v[k] = (unsigned)(x > 255 ? 255 : x);
            }
            img.px[i] = kb_rgb(v[0], v[1], v[2]);
        }
        ok = make_texture(s, img.px, (uint32_t)img.width, (uint32_t)img.height, true, true, &s->tex_felt);
        kb_image_free(&img);
        return ok;
    }
    enum { N = 128 };
    uint32_t *px = malloc((size_t)N * N * sizeof(uint32_t));
    if (!px) return fail(s, "felt memory");
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            float n = value_noise((float)x / 8.0f, (float)y / 8.0f, 11u, N / 8) * 0.6f +
                      value_noise((float)x / 2.0f, (float)y / 2.0f, 29u, N / 2) * 0.4f;
            px[y * N + x] = gray(0.86f + 0.08f * n);
        }
    ok = make_texture(s, px, N, N, true, true, &s->tex_felt);
    free(px);
    return ok;
}

static bool wood_texture(kb_scene *s)
{
    kb_image img = {0};
    bool ok;
    if (load_art(s, "wood.png", &img)) {
        ok = make_texture(s, img.px, (uint32_t)img.width, (uint32_t)img.height, true, true, &s->tex_wood);
        kb_image_free(&img);
        return ok;
    }
    enum { WW = 256, WH = 64 };
    uint32_t *px = malloc((size_t)WW * WH * sizeof(uint32_t));
    if (!px) return fail(s, "wood memory");
    for (int y = 0; y < WH; ++y)
        for (int x = 0; x < WW; ++x) {
            float n = value_noise((float)x / 32.0f, (float)y / 3.0f, 7u, WW / 32);
            float grain = 0.5f + 0.5f * sinf((float)y * 0.9f + n * 6.0f);
            float g = 0.75f + 0.25f * grain;
            px[y * WW + x] = kb_rgb((unsigned)(120 * g), (unsigned)(58 * g), (unsigned)(30 * g));
        }
    ok = make_texture(s, px, WW, WH, true, true, &s->tex_wood);
    free(px);
    return ok;
}

static bool cue_texture(kb_scene *s)
{
    kb_image img = {0};
    bool ok;
    if (load_art(s, "cue.png", &img)) {
        ok = make_texture(s, img.px, (uint32_t)img.width, (uint32_t)img.height, false, true, &s->tex_cue);
        kb_image_free(&img);
        return ok;
    }
    enum { CW = 512, CH = 16 };
    uint32_t *px = malloc((size_t)CW * CH * sizeof(uint32_t));
    if (!px) return fail(s, "cue memory");
    for (int y = 0; y < CH; ++y)
        for (int x = 0; x < CW; ++x) {
            float u = (float)x / (float)CW;
            uint32_t c;
            if (u < 0.03f) c = kb_rgb(20, 20, 22);
            else if (u < 0.25f) c = (x / 6) % 7 == 0 ? kb_rgb(214, 186, 120) : kb_rgb(36, 22, 16);
            else if (u < 0.45f) c = ((x + y) & 3) ? kb_rgb(26, 26, 30) : kb_rgb(44, 44, 50);
            else if (u < 0.66f) c = kb_rgb(92, 40, 24);
            else if (u < 0.68f) c = kb_rgb(200, 202, 210);
            else if (u < 0.975f) c = kb_rgb(226, 204, 160);
            else if (u < 0.993f) c = kb_rgb(244, 244, 240);
            else c = kb_rgb(52, 92, 156);
            px[y * CW + x] = c;
        }
    ok = make_texture(s, px, CW, CH, false, true, &s->tex_cue);
    free(px);
    return ok;
}

static bool simple_art(kb_scene *s, const char *name, bool repeat, kr3d_texture_handle *out)
{
    kb_image img = {0};
    if (!load_art(s, name, &img)) return false;
    bool ok = make_texture(s, img.px, (uint32_t)img.width, (uint32_t)img.height, repeat, true, out);
    kb_image_free(&img);
    return ok;
}

static bool blob_texture(kb_scene *s)
{
    enum { N = 64 };
    uint32_t px[N * N];
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            float dx = ((float)x + 0.5f) / (float)N * 2 - 1, dy = ((float)y + 0.5f) / (float)N * 2 - 1;
            float d = sqrtf(dx * dx + dy * dy);
            float a = d >= 1 ? 0 : (1 - d) * (1 - d) * (3 - 2 * (1 - d));
            px[y * N + x] = kb_rgba(255, 255, 255, (unsigned)(a * 255.0f));
        }
    return make_texture(s, px, N, N, false, false, &s->tex_blob);
}

static bool ball_textures(kb_scene *s)
{
    uint32_t *px = malloc((size_t)BALL_TEX_W * BALL_TEX_H * sizeof(uint32_t));
    if (!px) return fail(s, "ball memory");
    for (uint8_t i = 0; i < 16; ++i) {
        if (!kb_ball_texture_generate(i, px, BALL_TEX_W, BALL_TEX_H) ||
            !make_texture(s, px, BALL_TEX_W, BALL_TEX_H, false, true, &s->tex_ball[i])) {
            free(px);
            return fail(s, "ball texture");
        }
    }
    free(px);
    return true;
}

static bool mat(kb_scene *s, kr3d_texture_handle t, uint32_t rgba, uint32_t flags, kr3d_alpha_mode a, float rough,
                float spec, kr3d_material_handle *out)
{
    return kb_gfx_material(s->gfx, t, rgba, flags, a, rough, spec, out) || fail(s, "material");
}

static bool cloth_materials(kb_scene *s, uint32_t rgb)
{
    kb_gfx_material_destroy(s->gfx, s->m_cloth);
    kb_gfx_material_destroy(s->gfx, s->m_cushion);
    kb_gfx_material_destroy(s->gfx, s->m_spot);
    s->m_cloth = s->m_cushion = s->m_spot = 0;
    s->cloth_rgb = rgb;
    return mat(s, s->tex_felt, rgb | UINT32_C(0xff000000), 0, KR3D_ALPHA_OPAQUE, 0.95f, 0.03f, &s->m_cloth) &&
           mat(s, s->tex_felt, kb_color_scale(rgb, 0.92f) | UINT32_C(0xff000000), 0, KR3D_ALPHA_OPAQUE, 0.9f, 0.05f,
               &s->m_cushion) &&
           mat(s, 0, kb_rgba(250, 250, 240, 120), KR3D_MATERIAL_UNLIT, KR3D_ALPHA_BLEND, 1, 0, &s->m_spot);
}

static bool materials(kb_scene *s)
{
    static const uint32_t palette[KB_SCENE_COLOR_COUNT] = {
        0xe6ffffffu, 0x80ffffffu, 0xf040c8ffu, 0xe0ffe060u, 0xe04848ffu, 0xe070ff70u};
    /* palette entries are written as AABBGGRR. */
    if (!cloth_materials(s, kb_rgb(26, 112, 68))) return false;
    if (!mat(s, s->tex_wood, kb_rgb(255, 255, 255), 0, KR3D_ALPHA_OPAQUE, 0.35f, 0.35f, &s->m_wood) ||
        !mat(s, s->tex_wood, kb_rgb(150, 140, 135), 0, KR3D_ALPHA_OPAQUE, 0.6f, 0.15f, &s->m_body) ||
        !mat(s, 0, kb_rgb(6, 6, 8), KR3D_MATERIAL_UNLIT, KR3D_ALPHA_OPAQUE, 1, 0, &s->m_pocket) ||
        !mat(s, 0, kb_rgb(30, 22, 18), 0, KR3D_ALPHA_OPAQUE, 0.4f, 0.3f, &s->m_rim) ||
        !mat(s, 0, kb_rgb(236, 230, 214), 0, KR3D_ALPHA_OPAQUE, 0.2f, 0.6f, &s->m_sight) ||
        !mat(s, s->tex_floor, s->tex_floor ? kb_rgb(180, 176, 176) : kb_rgb(52, 26, 30), 0, KR3D_ALPHA_OPAQUE, 1, 0,
             &s->m_floor) ||
        !mat(s, s->tex_room, s->tex_room ? kb_rgb(205, 200, 195) : kb_rgb(255, 255, 255), KR3D_MATERIAL_UNLIT,
             KR3D_ALPHA_OPAQUE, 1, 0, &s->m_room) ||
        !mat(s, s->tex_blob, kb_rgba(0, 0, 0, 150), KR3D_MATERIAL_UNLIT, KR3D_ALPHA_BLEND, 1, 0, &s->m_shadow) ||
        !mat(s, s->tex_cue, kb_rgb(255, 255, 255), 0, KR3D_ALPHA_OPAQUE, 0.3f, 0.45f, &s->m_cue) ||
        !mat(s, 0, kb_rgba(255, 255, 255, 80), 0, KR3D_ALPHA_BLEND, 0.3f, 0.2f, &s->m_ghost))
        return false;
    for (int i = 0; i < 16; ++i)
        if (!mat(s, s->tex_ball[i], kb_rgb(255, 255, 255), 0, KR3D_ALPHA_OPAQUE, 0.12f, 0.55f, &s->m_ball[i]))
            return false;
    for (int i = 0; i < KB_SCENE_COLOR_COUNT; ++i)
        if (!mat(s, 0, palette[i], KR3D_MATERIAL_UNLIT, KR3D_ALPHA_BLEND, 1, 0, &s->m_colors[i])) return false;
    for (int i = 0; i < GLOW_LEVELS; ++i) {
        unsigned a = (unsigned)(40 + 200 * i / (GLOW_LEVELS - 1));
        if (!mat(s, 0, kb_rgba(255, 206, 72, a), KR3D_MATERIAL_UNLIT, KR3D_ALPHA_BLEND, 1, 0, &s->m_glow[i]))
            return false;
    }
    return true;
}

kb_scene *kb_scene_create(kb_gfx *gfx, const kb_physics_profile *profile)
{
    kb_scene *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->gfx = gfx;
    s->profile = profile ? *profile : kb_physics_default_profile();
    s->W = (float)s->profile.table_half_width;
    s->L = (float)s->profile.table_half_length;
    s->r = (float)s->profile.ball_radius;
    s->corner_hole = (float)s->profile.pocket_radius * 1.13f;
    s->side_hole = (float)s->profile.pocket_radius * 1.08f;
    for (uint8_t p = 0; p < KB_POCKET_COUNT; ++p) {
        double x = 0, y = 0;
        (void)kb_table_pocket_center(p, s->profile.table_half_width, s->profile.table_half_length, &x, &y);
        bool side = p == KB_POCKET_SIDE_LEFT || p == KB_POCKET_SIDE_RIGHT;
        float sx = x < 0 ? -1.0f : 1.0f, sy = y < 0 ? -1.0f : (y > 0 ? 1.0f : 0.0f);
        s->hole_center[p] = side ? v3_make((float)x + sx * SIDE_HOLE_OFFSET, (float)y, 0)
                                 : v3_make((float)x + sx * CORNER_HOLE_OFFSET, (float)y + sy * CORNER_HOLE_OFFSET, 0);
        s->hole_radius[p] = side ? s->side_hole : s->corner_hole;
    }
    mesh_builder b = {0}, b2 = {0};
    bool ok = gfx && felt_texture(s) && wood_texture(s) && cue_texture(s) && blob_texture(s) && ball_textures(s);
    if (ok) {
        (void)simple_art(s, "room.png", true, &s->tex_room);
        (void)simple_art(s, "floor.png", true, &s->tex_floor);
        ok = materials(s);
    }
    if (ok) { build_cloth(s, &b); ok = upload(s, &b, &s->cloth, "cloth mesh"); }
    if (ok) { build_cushions(s, &b); ok = upload(s, &b, &s->cushions, "cushion mesh"); }
    if (ok) { build_rail_tops(s, &b); ok = upload(s, &b, &s->rails, "rail mesh"); }
    if (ok) { build_body(s, &b); ok = upload(s, &b, &s->body, "body mesh"); }
    if (ok) {
        build_pockets(s, &b, &b2);
        ok = upload(s, &b, &s->pockets, "pocket mesh") && upload(s, &b2, &s->rims, "rim mesh");
    }
    if (ok) { build_sights(s, &b); ok = upload(s, &b, &s->sights, "sight mesh"); }
    if (ok) { build_floor(s, &b); ok = upload(s, &b, &s->floor, "floor mesh"); }
    if (ok) { build_room(&b, s->tex_room != 0); ok = upload(s, &b, &s->room, "room mesh"); }
    if (ok) {
        /* The software rasterizer pays per triangle on every band. */
        bool soft = kb_gfx_get_kind(gfx) == KB_GFX_SOFT;
        build_sphere(&b, soft ? 24 : 32, soft ? 16 : 24);
        ok = upload(s, &b, &s->sphere, "sphere mesh");
    }
    if (ok) { build_quad(&b, -1, 1, -1, 1); ok = upload(s, &b, &s->blob, "blob mesh"); }
    if (ok) { build_quad(&b, 0, 1, -0.5f, 0.5f); ok = upload(s, &b, &s->line_quad, "line mesh"); }
    if (ok) { build_quad(&b, -1, 1, -1, 1); ok = upload(s, &b, &s->screen_quad, "screen mesh"); }
    if (ok) { build_disc(&b, 0, 32); ok = upload(s, &b, &s->disc, "disc mesh"); }
    static const float ring_inner[RING_VARIANTS] = {0.9f, 0.8f, 0.6f};
    for (int i = 0; ok && i < RING_VARIANTS; ++i) {
        build_disc(&b, ring_inner[i], 48);
        ok = upload(s, &b, &s->rings[i], "ring mesh");
    }
    if (ok) { build_cue(&b); ok = upload(s, &b, &s->cue, "cue mesh"); }
    mb_free(&b);
    mb_free(&b2);
    if (!ok) {
        fprintf(stderr, "scene: %s\n", s->error);
        kb_scene_destroy(s);
        return NULL;
    }
    return s;
}

void kb_scene_destroy(kb_scene *s)
{
    if (!s) return;
    free(s->overlay_shadow);
    free(s);
}

kb_scene_view kb_scene_view_default(const kb_physics_world *world)
{
    kb_scene_view v;
    memset(&v, 0, sizeof v);
    v.world = world;
    v.eye[0] = 1.6; v.eye[1] = -2.2; v.eye[2] = 1.5;
    v.up[2] = 1.0;
    v.fov_y = 0.78f;
    v.cloth_rgb = kb_rgb(26, 112, 68);
    v.highlight_pocket = -1;
    v.show_room = true;
    return v;
}

void kb_scene_add_line(kb_scene_view *v, float x0, float y0, float x1, float y1, float width, kb_scene_color color,
                       bool dashed)
{
    if (!v || v->line_count >= KB_SCENE_MAX_LINES) return;
    v->lines[v->line_count++] = (kb_scene_line){x0, y0, x1, y1, width, color, dashed};
}

void kb_scene_add_ring(kb_scene_view *v, float x, float y, float radius, float thickness, kb_scene_color color)
{
    if (!v || v->ring_count >= KB_SCENE_MAX_RINGS) return;
    v->rings[v->ring_count++] = (kb_scene_ring){x, y, radius, thickness, color};
}

static bool camera_matrices(const kb_scene_view *v, unsigned w, unsigned h, kr3d_mat4 *view, kr3d_mat4 *proj)
{
    kr3d_vec3 eye = {(float)v->eye[0], (float)v->eye[1], (float)v->eye[2]};
    kr3d_vec3 target = {(float)v->target[0], (float)v->target[1], (float)v->target[2]};
    kr3d_vec3 up = {(float)v->up[0], (float)v->up[1], (float)v->up[2]};
    float fov = v->fov_y > 0.1f && v->fov_y < 2.5f ? v->fov_y : 0.78f;
    if (!w || !h) return false;
    return kr3d_mat4_look_at(eye, target, up, view) &&
           kr3d_mat4_perspective(fov, (float)w / (float)h, 0.02f, 40.0f, proj);
}

bool kb_scene_project(const kb_scene_view *v, unsigned w, unsigned h, const double p[3], double *px, double *py)
{
    kr3d_mat4 view, proj;
    if (!v || !p || !px || !py || !camera_matrices(v, w, h, &view, &proj)) return false;
    kr3d_mat4 clip = kr3d_mat4_mul(proj, view);
    const float *m = clip.m;
    float x = (float)p[0], y = (float)p[1], z = (float)p[2];
    float cx = m[0] * x + m[4] * y + m[8] * z + m[12];
    float cy = m[1] * x + m[5] * y + m[9] * z + m[13];
    float cw = m[3] * x + m[7] * y + m[11] * z + m[15];
    if (cw <= 1e-6f) return false;
    *px = ((double)(cx / cw) * 0.5 + 0.5) * (double)w;
    *py = (0.5 - (double)(cy / cw) * 0.5) * (double)h;
    return true;
}

bool kb_scene_unproject(const kb_scene_view *v, unsigned w, unsigned h, double px, double py, double plane_z,
                        double out[3])
{
    kr3d_mat4 view, proj;
    bool ok = false;
    if (!v || !out || !camera_matrices(v, w, h, &view, &proj)) return false;
    kr3d_mat4 inv = kb_gfx_mat4_inverse(kr3d_mat4_mul(proj, view), &ok);
    if (!ok) return false;
    float nx = (float)(px / (double)w * 2.0 - 1.0), ny = (float)(1.0 - py / (double)h * 2.0);
    float pts[2][3];
    for (int k = 0; k < 2; ++k) {
        float nz = k ? 1.0f : -1.0f;
        const float *m = inv.m;
        float x = m[0] * nx + m[4] * ny + m[8] * nz + m[12];
        float y = m[1] * nx + m[5] * ny + m[9] * nz + m[13];
        float z = m[2] * nx + m[6] * ny + m[10] * nz + m[14];
        float ww = m[3] * nx + m[7] * ny + m[11] * nz + m[15];
        if (fabsf(ww) < 1e-12f) return false;
        pts[k][0] = x / ww;
        pts[k][1] = y / ww;
        pts[k][2] = z / ww;
    }
    double dz = (double)(pts[1][2] - pts[0][2]);
    if (fabs(dz) < 1e-12) return false;
    double t = (plane_z - (double)pts[0][2]) / dz;
    if (t < 0) return false;
    out[0] = (double)pts[0][0] + t * (double)(pts[1][0] - pts[0][0]);
    out[1] = (double)pts[0][1] + t * (double)(pts[1][1] - pts[0][1]);
    out[2] = plane_z;
    return isfinite(out[0]) && isfinite(out[1]);
}

static kr3d_mat4 trs(float x, float y, float z, float angle, float sx, float sy, float sz)
{
    float qz = sinf(angle * 0.5f), qw = cosf(angle * 0.5f);
    return kr3d_mat4_mul(kr3d_mat4_translate((kr3d_vec3){x, y, z}),
                         kr3d_mat4_mul(kr3d_mat4_from_quat((kr3d_quat){0, 0, qz, qw}),
                                       kr3d_mat4_scale((kr3d_vec3){sx, sy, sz})));
}

static bool draw(kb_scene *s, const gpu_mesh *m, kr3d_material_handle mat_handle, kr3d_mat4 model)
{
    if (!m->ready || !mat_handle) return true;
    return kb_gfx_draw(s->gfx, m->handle, mat_handle, model) || fail(s, "draw");
}

static bool draw_cue(kb_scene *s, const kb_scene_view *v, const kb_ball *cue)
{
    float r = s->r;
    float a = (float)v->cue_angle, e = (float)v->cue_elevation;
    v3 dir = v3_make(cosf(a) * cosf(e), sinf(a) * cosf(e), -sinf(e)); /* travel direction */
    v3 side = v3_norm(v3_make(-sinf(a), cosf(a), 0));
    v3 up = v3_norm(v3_cross(side, dir));
    v3 center = v3_make((float)cue->position.x, (float)cue->position.y, (float)cue->position.z);
    float ox = (float)v->cue_tip_x * r * 0.55f, oy = (float)v->cue_tip_y * r * 0.55f;
    /* Strike point on the ball surface, then pull the tip back. */
    v3 strike = v3_add(center, v3_add(v3_scale(side, -ox), v3_scale(up, oy)));
    float behind = sqrtf(fmaxf(0, r * r - ox * ox - oy * oy));
    strike = v3_sub(strike, v3_scale(dir, behind));
    v3 tip = v3_sub(strike, v3_scale(dir, 0.004f + (float)v->cue_pull));
    v3 axis = v3_scale(dir, -1.0f); /* mesh +x runs tip -> butt */
    v3 yb = side, zb = v3_cross(axis, yb);
    kr3d_mat4 m = {{axis.x, axis.y, axis.z, 0, yb.x, yb.y, yb.z, 0, zb.x, zb.y, zb.z, 0, tip.x, tip.y, tip.z, 1}};
    return draw(s, &s->cue, s->m_cue, m);
}

static bool draw_line(kb_scene *s, const kb_scene_line *l)
{
    float dx = l->x1 - l->x0, dy = l->y1 - l->y0, len = sqrtf(dx * dx + dy * dy);
    if (len < 1e-4f || l->color >= KB_SCENE_COLOR_COUNT) return true;
    float ang = atan2f(dy, dx), w = l->width > 0 ? l->width : 0.004f;
    kr3d_material_handle m = s->m_colors[l->color];
    if (!l->dashed) return draw(s, &s->line_quad, m, trs(l->x0, l->y0, 0.0012f, ang, len, w, 1));
    const float on = 0.028f, off = 0.018f;
    for (float t = 0; t < len; t += on + off) {
        float seg = fminf(on, len - t);
        if (!draw(s, &s->line_quad, m, trs(l->x0 + dx / len * t, l->y0 + dy / len * t, 0.0012f, ang, seg, w, 1)))
            return false;
    }
    return true;
}

static bool draw_ring(kb_scene *s, float x, float y, float z, float radius, float thickness,
                      kr3d_material_handle m)
{
    float ratio = radius > 0 ? 1.0f - thickness / radius : 0.8f;
    int variant = ratio > 0.85f ? 0 : (ratio > 0.7f ? 1 : 2);
    return draw(s, &s->rings[variant], m, trs(x, y, z, 0, radius, radius, 1));
}

static bool upload_overlay(kb_scene *s, const kb_canvas *o)
{
    unsigned w = (unsigned)o->width, h = (unsigned)o->height;
    bool srgb = kb_gfx_srgb_output(s->gfx);
    if (!s->tex_overlay || s->overlay_w != w || s->overlay_h != h) {
        kb_gfx_material_destroy(s->gfx, s->m_overlay);
        kb_gfx_texture_destroy(s->gfx, s->tex_overlay);
        s->m_overlay = 0;
        s->tex_overlay = 0;
        free(s->overlay_shadow);
        s->overlay_shadow = malloc((size_t)w * h * sizeof(uint32_t));
        if (!s->overlay_shadow) return fail(s, "overlay memory");
        memcpy(s->overlay_shadow, o->px, (size_t)w * h * sizeof(uint32_t));
        uint32_t *src = s->overlay_shadow;
        uint32_t *tmp = NULL;
        if (srgb) {
            tmp = malloc((size_t)w * h * sizeof(uint32_t));
            if (!tmp) return fail(s, "overlay memory");
            for (size_t i = 0; i < (size_t)w * h; ++i) tmp[i] = kb_gfx_srgb_to_linear_rgba(src[i]);
            src = tmp;
        }
        /* Upload raw (already linearized) texels: bypass kb_gfx decoding. */
        bool was = kb_gfx_srgb_output(s->gfx);
        kb_gfx_force_srgb_output(s->gfx, false);
        kb_gfx_texture_desc d = {w, h, src, false, false, false};
        bool ok = kb_gfx_texture(s->gfx, &d, &s->tex_overlay);
        if (ok) ok = kb_gfx_material(s->gfx, s->tex_overlay, kb_rgb(255, 255, 255), KR3D_MATERIAL_UNLIT,
                                     KR3D_ALPHA_BLEND, 1, 0, &s->m_overlay);
        kb_gfx_force_srgb_output(s->gfx, was);
        free(tmp);
        s->overlay_w = w;
        s->overlay_h = h;
        return ok || fail(s, "overlay texture");
    }
    /* Upload only the 64x64 tiles that changed since the last frame. */
    enum { TILE = 64 };
    uint32_t staging[TILE * TILE];
    for (unsigned ty = 0; ty < h; ty += TILE)
        for (unsigned tx = 0; tx < w; tx += TILE) {
            unsigned tw = w - tx < TILE ? w - tx : TILE, th = h - ty < TILE ? h - ty : TILE;
            bool dirty = false;
            for (unsigned y = 0; y < th && !dirty; ++y)
                dirty = memcmp(&s->overlay_shadow[(size_t)(ty + y) * w + tx], &o->px[(size_t)(ty + y) * w + tx],
                               tw * sizeof(uint32_t)) != 0;
            if (!dirty) continue;
            for (unsigned y = 0; y < th; ++y) {
                memcpy(&s->overlay_shadow[(size_t)(ty + y) * w + tx], &o->px[(size_t)(ty + y) * w + tx],
                       tw * sizeof(uint32_t));
                for (unsigned x = 0; x < tw; ++x) {
                    uint32_t c = o->px[(size_t)(ty + y) * w + tx + x];
                    staging[y * tw + x] = srgb ? kb_gfx_srgb_to_linear_rgba(c) : c;
                }
            }
            if (!kb_gfx_texture_update(s->gfx, s->tex_overlay, tx, ty, tw, th, staging))
                return fail(s, "overlay update");
        }
    return true;
}

bool kb_scene_render(kb_scene *s, const kb_scene_view *v, unsigned width, unsigned height, uint32_t *color,
                     float *depth, const kb_canvas *overlay, kr3d_frame_result *result)
{
    kr3d_mat4 view, proj;
    if (!s || !v || !v->world || !camera_matrices(v, width, height, &view, &proj)) {
        if (s) (void)snprintf(s->error, sizeof s->error, "invalid camera or view");
        return false;
    }
    const kb_physics_world *w = v->world;
    bool gl = kb_gfx_get_kind(s->gfx) == KB_GFX_GL;
    if (v->cloth_rgb != s->cloth_rgb && !cloth_materials(s, v->cloth_rgb)) return false;
    if (gl && overlay && overlay->px && !upload_overlay(s, overlay)) return false;
    kb_gfx_frame f = {width, height, color, depth, kb_rgb(10, 10, 13), view, proj, {-0.28f, -0.42f, -1.0f}, 0.44f,
                      0.68f};
    if (!kb_gfx_begin(s->gfx, &f)) return fail(s, "frame begin");
    kr3d_mat4 id = kr3d_mat4_identity();
    bool ok = true;
    if (v->skip_world) goto overlay_only;
    if (v->show_room) ok = draw(s, &s->room, s->m_room, id) && draw(s, &s->floor, s->m_floor, id);
    ok = ok && draw(s, &s->body, s->m_body, id) && draw(s, &s->rails, s->m_wood, id) &&
         draw(s, &s->cloth, s->m_cloth, id) && draw(s, &s->cushions, s->m_cushion, id) &&
         draw(s, &s->pockets, s->m_pocket, id) && draw(s, &s->rims, s->m_rim, id) &&
         draw(s, &s->sights, s->m_sight, id);
    /* Cloth spots. */
    ok = ok && draw(s, &s->disc, s->m_spot, trs(0, s->L * 0.5f, 0.0005f, 0, 0.009f, 0.009f, 1)) &&
         draw(s, &s->disc, s->m_spot, trs(0, -s->L * 0.5f, 0.0005f, 0, 0.009f, 0.009f, 1));
    /* Pocket highlight and flashes. */
    if (ok && v->highlight_pocket >= 0 && v->highlight_pocket < (int)KB_POCKET_COUNT) {
        v3 c = s->hole_center[v->highlight_pocket];
        float pulse = 0.5f + 0.5f * sinf(v->time * 5.0f);
        int level = 2 + (int)(pulse * 3.0f);
        ok = draw_ring(s, c.x, c.y, 0.0016f, s->hole_radius[v->highlight_pocket] + 0.006f, 0.010f, s->m_glow[level]) &&
             draw_ring(s, c.x, c.y, RAIL_Z + 0.0016f, s->hole_radius[v->highlight_pocket] + 0.014f, 0.006f,
                       s->m_glow[level]);
    }
    for (int i = 0; ok && i < v->flash_count; ++i) {
        const kb_scene_flash *fl = &v->flashes[i];
        float t = fl->t < 0 ? 0 : (fl->t > 1 ? 1 : fl->t);
        int level = (int)((1.0f - t) * (GLOW_LEVELS - 1) + 0.5f);
        ok = draw_ring(s, fl->x, fl->y, RAIL_Z + 0.002f, 0.07f + 0.10f * t, 0.012f + 0.01f * (1 - t), s->m_glow[level]);
    }
    /* Aim decals on the cloth. */
    for (int i = 0; ok && i < v->line_count; ++i) ok = draw_line(s, &v->lines[i]);
    for (int i = 0; ok && i < v->ring_count; ++i) {
        const kb_scene_ring *rg = &v->rings[i];
        if (rg->color < KB_SCENE_COLOR_COUNT)
            ok = draw_ring(s, rg->x, rg->y, 0.0014f, rg->radius, rg->thickness, s->m_colors[rg->color]);
    }
    /* Ball shadows, then balls. */
    for (unsigned i = 0; ok && i < KB_MAX_BALLS; ++i) {
        const kb_ball *b = &w->balls[i];
        if (!b->active || b->pocketed) continue;
        float x = (float)b->position.x + s->r * 0.28f, y = (float)b->position.y + s->r * 0.42f;
        ok = draw(s, &s->blob, s->m_shadow, trs(x, y, 0.0009f, 0.6f, s->r * 1.25f, s->r * 1.05f, 1));
    }
    for (unsigned i = 0; ok && i < KB_MAX_BALLS; ++i) {
        const kb_ball *b = &w->balls[i];
        if (!b->active || b->pocketed) continue;
        kr3d_quat q = {(float)b->orientation.x, (float)b->orientation.y, (float)b->orientation.z,
                       (float)b->orientation.w};
        kr3d_mat4 model = kr3d_mat4_mul(
            kr3d_mat4_translate((kr3d_vec3){(float)b->position.x, (float)b->position.y, (float)b->position.z}),
            kr3d_mat4_mul(kr3d_mat4_from_quat(q), kr3d_mat4_scale((kr3d_vec3){s->r, s->r, s->r})));
        ok = draw(s, &s->sphere, s->m_ball[i], model);
    }
    if (ok && v->placement && w->balls[0].active) {
        ok = draw_ring(s, (float)w->balls[0].position.x, (float)w->balls[0].position.y, 0.0015f, s->r * 1.45f,
                       s->r * 0.3f, s->m_colors[v->placement_valid ? KB_SCENE_GREEN : KB_SCENE_RED]);
    }
    if (ok && v->ghost_ball) {
        ok = draw_ring(s, (float)v->ghost_x, (float)v->ghost_y, 0.0015f, s->r, s->r * 0.16f,
                       s->m_colors[KB_SCENE_WHITE]) &&
             draw(s, &s->sphere, s->m_ghost, trs((float)v->ghost_x, (float)v->ghost_y, s->r, 0, s->r, s->r, s->r));
    }
    if (ok && v->show_cue && w->balls[0].active && !w->balls[0].pocketed) ok = draw_cue(s, v, &w->balls[0]);
overlay_only:
    if (ok && gl && overlay && s->m_overlay) {
        /* Full-screen quad: model = inverse(P*V) maps NDC back to world. */
        bool inv_ok = false;
        kr3d_mat4 inv = kb_gfx_mat4_inverse(kr3d_mat4_mul(proj, view), &inv_ok);
        if (inv_ok) {
            kr3d_mat4 ndc = kr3d_mat4_mul(kr3d_mat4_translate((kr3d_vec3){0, 0, -0.9995f}),
                                          kr3d_mat4_scale((kr3d_vec3){1, 1, 1}));
            ok = draw(s, &s->screen_quad, s->m_overlay, kr3d_mat4_mul(inv, ndc));
        }
    }
    kr3d_frame_result local = {.struct_size = sizeof local};
    if (!kb_gfx_end(s->gfx, result ? result : &local)) return fail(s, "frame end");
    if (!ok) return false;
    if (!gl && overlay && overlay->px && color) kb_canvas_composite(color, (int)width, (int)height, overlay);
    return true;
}
