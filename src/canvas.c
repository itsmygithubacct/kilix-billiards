#include "kb_canvas.h"

#include "kilix_assets.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static float clampf(float v, float lo, float hi)
{
    if (!(v > lo)) return lo;
    if (v > hi) return hi;
    return v;
}

static unsigned channel(uint32_t c, unsigned shift)
{
    return (unsigned)((c >> shift) & 255u);
}

static unsigned to_byte(float v)
{
    v = clampf(v, 0.0f, 255.0f);
    return (unsigned)(v + 0.5f);
}

uint32_t kb_color_alpha(uint32_t color, float alpha_scale)
{
    float a = (float)channel(color, 24u) * clampf(alpha_scale, 0.0f, 1.0f);
    return (color & UINT32_C(0x00ffffff)) | ((uint32_t)to_byte(a) << 24u);
}

uint32_t kb_color_mix(uint32_t a, uint32_t b, float t)
{
    unsigned out[4];
    t = clampf(t, 0.0f, 1.0f);
    for (unsigned i = 0; i < 4; ++i) {
        float x = (float)channel(a, i * 8u), y = (float)channel(b, i * 8u);
        out[i] = to_byte(x + (y - x) * t);
    }
    return kb_rgba(out[0], out[1], out[2], out[3]);
}

uint32_t kb_color_scale(uint32_t color, float k)
{
    return kb_rgba(to_byte((float)channel(color, 0u) * k), to_byte((float)channel(color, 8u) * k),
                   to_byte((float)channel(color, 16u) * k), channel(color, 24u));
}

bool kb_canvas_init(kb_canvas *c, int width, int height)
{
    if (!c || width <= 0 || height <= 0 || (size_t)width > SIZE_MAX / sizeof(uint32_t) / (size_t)height)
        return false;
    memset(c, 0, sizeof(*c));
    c->px = calloc((size_t)width * (size_t)height, sizeof(uint32_t));
    if (!c->px) return false;
    c->width = width;
    c->height = height;
    c->owned = true;
    kb_canvas_reset_clip(c);
    return true;
}

void kb_canvas_wrap(kb_canvas *c, uint32_t *pixels, int width, int height)
{
    if (!c) return;
    memset(c, 0, sizeof(*c));
    c->px = pixels;
    c->width = width;
    c->height = height;
    kb_canvas_reset_clip(c);
}

void kb_canvas_free(kb_canvas *c)
{
    if (!c) return;
    if (c->owned) free(c->px);
    memset(c, 0, sizeof(*c));
}

void kb_canvas_clear(kb_canvas *c, uint32_t color)
{
    if (!c || !c->px) return;
    size_t n = (size_t)c->width * (size_t)c->height;
    if (color == 0) {
        memset(c->px, 0, n * sizeof(uint32_t));
        return;
    }
    for (size_t i = 0; i < n; ++i) c->px[i] = color;
}

void kb_canvas_set_clip(kb_canvas *c, int x, int y, int w, int h)
{
    if (!c) return;
    c->clip_x0 = x < 0 ? 0 : x;
    c->clip_y0 = y < 0 ? 0 : y;
    c->clip_x1 = x + w > c->width ? c->width : x + w;
    c->clip_y1 = y + h > c->height ? c->height : y + h;
    if (c->clip_x1 < c->clip_x0) c->clip_x1 = c->clip_x0;
    if (c->clip_y1 < c->clip_y0) c->clip_y1 = c->clip_y0;
}

void kb_canvas_reset_clip(kb_canvas *c)
{
    if (!c) return;
    c->clip_x0 = 0;
    c->clip_y0 = 0;
    c->clip_x1 = c->width;
    c->clip_y1 = c->height;
}

static uint32_t blend_over(uint32_t dst, uint32_t src, float coverage)
{
    float sa = (float)channel(src, 24u) / 255.0f * coverage;
    if (sa <= 0.0f) return dst;
    float da = (float)channel(dst, 24u) / 255.0f;
    float oa = sa + da * (1.0f - sa);
    if (oa <= 1e-6f) return 0;
    unsigned out[3];
    for (unsigned i = 0; i < 3; ++i) {
        float s = (float)channel(src, i * 8u), d = (float)channel(dst, i * 8u);
        out[i] = to_byte((s * sa + d * da * (1.0f - sa)) / oa);
    }
    return kb_rgba(out[0], out[1], out[2], to_byte(oa * 255.0f));
}

void kb_canvas_blend(kb_canvas *c, int x, int y, uint32_t color, float coverage)
{
    if (!c || !c->px || x < c->clip_x0 || y < c->clip_y0 || x >= c->clip_x1 || y >= c->clip_y1)
        return;
    if (coverage <= 0.0f) return;
    if (coverage > 1.0f) coverage = 1.0f;
    uint32_t *p = &c->px[(size_t)y * (size_t)c->width + (size_t)x];
    if (coverage >= 1.0f && channel(color, 24u) == 255u) {
        *p = color;
        return;
    }
    *p = blend_over(*p, color, coverage);
}

typedef struct bounds { int x0, y0, x1, y1; } bounds;

static bool clip_bounds(const kb_canvas *c, float x0, float y0, float x1, float y1, bounds *b)
{
    if (!c || !c->px || !isfinite(x0) || !isfinite(y0) || !isfinite(x1) || !isfinite(y1)) return false;
    float fx0 = floorf(x0), fy0 = floorf(y0), fx1 = ceilf(x1), fy1 = ceilf(y1);
    b->x0 = fx0 < (float)c->clip_x0 ? c->clip_x0 : (int)fx0;
    b->y0 = fy0 < (float)c->clip_y0 ? c->clip_y0 : (int)fy0;
    b->x1 = fx1 > (float)c->clip_x1 ? c->clip_x1 : (int)fx1;
    b->y1 = fy1 > (float)c->clip_y1 ? c->clip_y1 : (int)fy1;
    return b->x0 < b->x1 && b->y0 < b->y1;
}

/* Signed distance to a rounded box centered at the origin. */
static float sd_round_box(float px, float py, float hw, float hh, float r)
{
    float qx = fabsf(px) - hw + r, qy = fabsf(py) - hh + r;
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    float inside = fmaxf(qx, qy);
    return sqrtf(ox * ox + oy * oy) + (inside < 0 ? inside : 0) - r;
}

void kb_canvas_fill_rect(kb_canvas *c, float x, float y, float w, float h, uint32_t color)
{
    bounds b;
    if (w <= 0 || h <= 0 || !clip_bounds(c, x, y, x + w, y + h, &b)) return;
    for (int py = b.y0; py < b.y1; ++py) {
        float cy = fminf((float)py + 1.0f, y + h) - fmaxf((float)py, y);
        if (cy <= 0) continue;
        for (int px = b.x0; px < b.x1; ++px) {
            float cx = fminf((float)px + 1.0f, x + w) - fmaxf((float)px, x);
            if (cx > 0) kb_canvas_blend(c, px, py, color, clampf(cx, 0, 1) * clampf(cy, 0, 1));
        }
    }
}

static void round_rect_impl(kb_canvas *c, float x, float y, float w, float h, float r,
                            float thickness, uint32_t top, uint32_t bottom, bool gradient)
{
    bounds b;
    if (w <= 0 || h <= 0) return;
    r = clampf(r, 0.0f, fminf(w, h) * 0.5f);
    if (!clip_bounds(c, x - 1, y - 1, x + w + 1, y + h + 1, &b)) return;
    float hw = w * 0.5f, hh = h * 0.5f, cx = x + hw, cy = y + hh;
    for (int py = b.y0; py < b.y1; ++py) {
        float fy = (float)py + 0.5f - cy;
        uint32_t color = top;
        if (gradient) color = kb_color_mix(top, bottom, ((float)py + 0.5f - y) / h);
        for (int px = b.x0; px < b.x1; ++px) {
            float d = sd_round_box((float)px + 0.5f - cx, fy, hw, hh, r), cov;
            if (thickness > 0) cov = clampf(thickness * 0.5f + 0.5f - fabsf(d + thickness * 0.5f), 0, 1);
            else cov = clampf(0.5f - d, 0, 1);
            if (cov > 0) kb_canvas_blend(c, px, py, color, cov);
        }
    }
}

void kb_canvas_fill_round_rect(kb_canvas *c, float x, float y, float w, float h, float radius,
                               uint32_t color)
{
    round_rect_impl(c, x, y, w, h, radius, 0, color, color, false);
}

void kb_canvas_stroke_round_rect(kb_canvas *c, float x, float y, float w, float h, float radius,
                                 float thickness, uint32_t color)
{
    if (thickness <= 0) return;
    round_rect_impl(c, x, y, w, h, radius, thickness, color, color, false);
}

void kb_canvas_gradient_round_rect(kb_canvas *c, float x, float y, float w, float h, float radius,
                                   uint32_t top, uint32_t bottom)
{
    round_rect_impl(c, x, y, w, h, radius, 0, top, bottom, true);
}

void kb_canvas_fill_circle(kb_canvas *c, float cx, float cy, float r, uint32_t color)
{
    bounds b;
    if (r <= 0 || !clip_bounds(c, cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1, &b)) return;
    for (int py = b.y0; py < b.y1; ++py) {
        float dy = (float)py + 0.5f - cy;
        for (int px = b.x0; px < b.x1; ++px) {
            float dx = (float)px + 0.5f - cx;
            float cov = clampf(r + 0.5f - sqrtf(dx * dx + dy * dy), 0, 1);
            if (cov > 0) kb_canvas_blend(c, px, py, color, cov);
        }
    }
}

void kb_canvas_ring(kb_canvas *c, float cx, float cy, float r, float thickness, uint32_t color)
{
    bounds b;
    float half = thickness * 0.5f;
    if (r <= 0 || thickness <= 0 ||
        !clip_bounds(c, cx - r - half - 1, cy - r - half - 1, cx + r + half + 1, cy + r + half + 1, &b))
        return;
    for (int py = b.y0; py < b.y1; ++py) {
        float dy = (float)py + 0.5f - cy;
        for (int px = b.x0; px < b.x1; ++px) {
            float dx = (float)px + 0.5f - cx;
            float cov = clampf(half + 0.5f - fabsf(sqrtf(dx * dx + dy * dy) - r), 0, 1);
            if (cov > 0) kb_canvas_blend(c, px, py, color, cov);
        }
    }
}

void kb_canvas_line(kb_canvas *c, float x0, float y0, float x1, float y1, float thickness,
                    uint32_t color)
{
    bounds b;
    float half = thickness * 0.5f;
    if (thickness <= 0 ||
        !clip_bounds(c, fminf(x0, x1) - half - 1, fminf(y0, y1) - half - 1, fmaxf(x0, x1) + half + 1,
                     fmaxf(y0, y1) + half + 1, &b))
        return;
    float vx = x1 - x0, vy = y1 - y0, len2 = vx * vx + vy * vy;
    for (int py = b.y0; py < b.y1; ++py) {
        for (int px = b.x0; px < b.x1; ++px) {
            float wx = (float)px + 0.5f - x0, wy = (float)py + 0.5f - y0;
            float t = len2 > 1e-12f ? clampf((wx * vx + wy * vy) / len2, 0, 1) : 0;
            float dx = wx - vx * t, dy = wy - vy * t;
            float cov = clampf(half + 0.5f - sqrtf(dx * dx + dy * dy), 0, 1);
            if (cov > 0) kb_canvas_blend(c, px, py, color, cov);
        }
    }
}

static float edge_distance(float px, float py, float ax, float ay, float bx, float by)
{
    float ex = bx - ax, ey = by - ay, len = sqrtf(ex * ex + ey * ey);
    if (len < 1e-6f) return 0;
    return ((px - ax) * ey - (py - ay) * ex) / len;
}

void kb_canvas_triangle(kb_canvas *c, float x0, float y0, float x1, float y1, float x2, float y2,
                        uint32_t color)
{
    bounds b;
    float area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    if (fabsf(area) < 1e-6f) return;
    if (area < 0) {
        float tx = x1, ty = y1;
        x1 = x2; y1 = y2; x2 = tx; y2 = ty;
    }
    if (!clip_bounds(c, fminf(x0, fminf(x1, x2)) - 1, fminf(y0, fminf(y1, y2)) - 1,
                     fmaxf(x0, fmaxf(x1, x2)) + 1, fmaxf(y0, fmaxf(y1, y2)) + 1, &b))
        return;
    for (int py = b.y0; py < b.y1; ++py) {
        for (int px = b.x0; px < b.x1; ++px) {
            float fx = (float)px + 0.5f, fy = (float)py + 0.5f;
            float d = fmaxf(edge_distance(fx, fy, x0, y0, x1, y1),
                            fmaxf(edge_distance(fx, fy, x1, y1, x2, y2), edge_distance(fx, fy, x2, y2, x0, y0)));
            float cov = clampf(0.5f - d, 0, 1);
            if (cov > 0) kb_canvas_blend(c, px, py, color, cov);
        }
    }
}

void kb_canvas_glow(kb_canvas *c, float cx, float cy, float radius, uint32_t color)
{
    bounds b;
    if (radius <= 0 || !clip_bounds(c, cx - radius, cy - radius, cx + radius, cy + radius, &b)) return;
    for (int py = b.y0; py < b.y1; ++py) {
        float dy = ((float)py + 0.5f - cy) / radius;
        for (int px = b.x0; px < b.x1; ++px) {
            float dx = ((float)px + 0.5f - cx) / radius;
            float d2 = dx * dx + dy * dy;
            if (d2 >= 1.0f) continue;
            float k = 1.0f - d2;
            kb_canvas_blend(c, px, py, color, k * k);
        }
    }
}

void kb_canvas_vignette(kb_canvas *c, float strength)
{
    if (!c || !c->px || strength <= 0) return;
    float hw = (float)c->width * 0.5f, hh = (float)c->height * 0.5f;
    for (int py = c->clip_y0; py < c->clip_y1; ++py) {
        float dy = ((float)py + 0.5f - hh) / hh;
        for (int px = c->clip_x0; px < c->clip_x1; ++px) {
            float dx = ((float)px + 0.5f - hw) / hw;
            float d = sqrtf(dx * dx * 0.7f + dy * dy * 0.9f);
            float a = clampf((d - 0.45f) * 1.2f, 0, 1) * strength;
            if (a > 0) kb_canvas_blend(c, px, py, kb_rgba(0, 0, 0, 255), a);
        }
    }
}

static uint32_t sample_bilinear(const kb_image *img, float u, float v)
{
    float fx = u * (float)img->width - 0.5f, fy = v * (float)img->height - 0.5f;
    int x0 = (int)floorf(fx), y0 = (int)floorf(fy);
    float tx = fx - (float)x0, ty = fy - (float)y0;
    int x1 = x0 + 1, y1 = y0 + 1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= img->width) x1 = img->width - 1;
    if (y1 >= img->height) y1 = img->height - 1;
    if (x0 >= img->width) x0 = img->width - 1;
    if (y0 >= img->height) y0 = img->height - 1;
    uint32_t a = img->px[(size_t)y0 * (size_t)img->width + (size_t)x0];
    uint32_t b = img->px[(size_t)y0 * (size_t)img->width + (size_t)x1];
    uint32_t cc = img->px[(size_t)y1 * (size_t)img->width + (size_t)x0];
    uint32_t d = img->px[(size_t)y1 * (size_t)img->width + (size_t)x1];
    return kb_color_mix(kb_color_mix(a, b, tx), kb_color_mix(cc, d, tx), ty);
}

void kb_canvas_blit(kb_canvas *c, const kb_image *img, float x, float y, float w, float h,
                    float opacity)
{
    bounds b;
    if (!img || !img->px || img->width <= 0 || img->height <= 0 || w <= 0 || h <= 0) return;
    if (!clip_bounds(c, x, y, x + w, y + h, &b)) return;
    for (int py = b.y0; py < b.y1; ++py) {
        float v = ((float)py + 0.5f - y) / h;
        if (v < 0 || v > 1) continue;
        for (int px = b.x0; px < b.x1; ++px) {
            float u = ((float)px + 0.5f - x) / w;
            if (u < 0 || u > 1) continue;
            kb_canvas_blend(c, px, py, sample_bilinear(img, u, v), opacity);
        }
    }
}

void kb_canvas_blit_cover(kb_canvas *c, const kb_image *img, float opacity)
{
    if (!c || !img || !img->px || img->width <= 0 || img->height <= 0) return;
    float scale = fmaxf((float)c->width / (float)img->width, (float)c->height / (float)img->height);
    float w = (float)img->width * scale, h = (float)img->height * scale;
    kb_canvas_blit(c, img, ((float)c->width - w) * 0.5f, ((float)c->height - h) * 0.5f, w, h, opacity);
}

void kb_canvas_composite(uint32_t *target, int width, int height, const kb_canvas *overlay)
{
    if (!target || !overlay || !overlay->px || overlay->width != width || overlay->height != height) return;
    size_t n = (size_t)width * (size_t)height;
    for (size_t i = 0; i < n; ++i) {
        uint32_t s = overlay->px[i];
        unsigned a = channel(s, 24u);
        if (a == 0) continue;
        if (a == 255) {
            target[i] = s;
            continue;
        }
        uint32_t d = target[i];
        unsigned out[3];
        for (unsigned k = 0; k < 3; ++k) {
            unsigned sv = channel(s, k * 8u), dv = channel(d, k * 8u);
            out[k] = (sv * a + dv * (255u - a) + 127u) / 255u;
        }
        target[i] = kb_rgba(out[0], out[1], out[2], 255u);
    }
}

bool kb_image_load_png(const char *path, kb_image *image)
{
    kilix_asset_image raw = {0};
    kilix_asset_limits limits;
    if (!path || !image) return false;
    memset(image, 0, sizeof(*image));
    kilix_asset_limits_init(&limits);
    limits.max_dimension = 4096u;
    if (kilix_asset_image_load_png(&raw, path, &limits) != KILIX_ASSET_OK) return false;
    image->px = malloc((size_t)raw.width * (size_t)raw.height * sizeof(uint32_t));
    if (!image->px) {
        kilix_asset_image_clear(&raw);
        return false;
    }
    for (uint32_t yy = 0; yy < raw.height; ++yy) {
        const uint8_t *row = raw.pixels + (size_t)yy * raw.stride;
        for (uint32_t xx = 0; xx < raw.width; ++xx) {
            const uint8_t *p = row + (size_t)xx * 4u;
            image->px[(size_t)yy * raw.width + xx] = kb_rgba(p[0], p[1], p[2], p[3]);
        }
    }
    image->width = (int)raw.width;
    image->height = (int)raw.height;
    kilix_asset_image_clear(&raw);
    return true;
}

void kb_image_free(kb_image *image)
{
    if (!image) return;
    free(image->px);
    memset(image, 0, sizeof(*image));
}
