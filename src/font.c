#include "kb_font.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define KB_PI_F 3.14159265358979323846f
#define FONT_MAX_POINTS 160
#define FONT_MAX_SEGMENTS 128
#define CACHE_SLOTS 1024u

/*
 * Glyph definitions.  Coordinates use a grid where the baseline is y=0 and
 * the cap height is y=1.  Polylines are separated by '|'.  A polyline is a
 * list of "x,y" points and "(cx,cy,rx,ry,a0,a1)" elliptical arcs (degrees,
 * swept from a0 to a1) that are appended to the current polyline.
 */
typedef struct glyph_def {
    char ch;
    float width;
    const char *path;
} glyph_def;

static const glyph_def glyph_defs[] = {
    {' ', 0.30f, ""},
    {'A', 0.66f, "0,0 0.33,1 0.66,0|0.13,0.34 0.53,0.34"},
    {'B', 0.56f, "0,0 0,1 0.3,1 (0.3,0.755,0.22,0.245,90,-90) 0,0.51|0.3,0.51 (0.32,0.255,0.24,0.255,90,-90) 0,0"},
    {'C', 0.63f, "(0.36,0.5,0.36,0.5,42,318)"},
    {'D', 0.62f, "0,0 0,1 0.24,1 (0.24,0.5,0.38,0.5,90,-90) 0,0"},
    {'E', 0.52f, "0.52,1 0,1 0,0 0.52,0|0,0.52 0.44,0.52"},
    {'F', 0.50f, "0.5,1 0,1 0,0|0,0.52 0.42,0.52"},
    {'G', 0.69f, "(0.35,0.5,0.34,0.5,45,355) 0.69,0.46 0.40,0.46"},
    {'H', 0.60f, "0,0 0,1|0.6,0 0.6,1|0,0.52 0.6,0.52"},
    {'I', 0.00f, "0,0 0,1"},
    {'J', 0.48f, "0.48,1 0.48,0.27 (0.25,0.27,0.23,0.27,0,-180)"},
    {'K', 0.60f, "0,0 0,1|0.58,1 0,0.38|0.19,0.56 0.6,0"},
    {'L', 0.50f, "0,1 0,0 0.5,0"},
    {'M', 0.74f, "0,0 0,1 0.37,0.32 0.74,1 0.74,0"},
    {'N', 0.60f, "0,0 0,1 0.6,0 0.6,1"},
    {'O', 0.74f, "(0.37,0.5,0.37,0.5,0,360)"},
    {'P', 0.56f, "0,0 0,1 0.32,1 (0.32,0.725,0.24,0.275,90,-90) 0,0.45"},
    {'Q', 0.76f, "(0.37,0.5,0.37,0.5,0,360)|0.46,0.24 0.76,-0.04"},
    {'R', 0.58f, "0,0 0,1 0.32,1 (0.32,0.725,0.24,0.275,90,-90) 0,0.45|0.28,0.45 0.58,0"},
    {'S', 0.56f, "(0.28,0.745,0.25,0.255,25,270) (0.29,0.25,0.27,0.25,90,-155)"},
    {'T', 0.60f, "0,1 0.6,1|0.3,1 0.3,0"},
    {'U', 0.60f, "0,1 0,0.3 (0.3,0.3,0.3,0.3,180,360) 0.6,1"},
    {'V', 0.64f, "0,1 0.32,0 0.64,1"},
    {'W', 0.90f, "0,1 0.22,0 0.45,0.72 0.68,0 0.9,1"},
    {'X', 0.62f, "0,1 0.62,0|0,0 0.62,1"},
    {'Y', 0.62f, "0,1 0.31,0.48 0.62,1|0.31,0.48 0.31,0"},
    {'Z', 0.58f, "0,1 0.58,1 0,0 0.58,0"},
    {'0', 0.60f, "(0.3,0.5,0.3,0.5,0,360)"},
    {'1', 0.32f, "0.02,0.78 0.3,1 0.3,0"},
    {'2', 0.58f, "(0.29,0.71,0.27,0.29,155,-35) 0,0 0.58,0"},
    {'3', 0.56f, "(0.28,0.755,0.25,0.245,155,-90) (0.28,0.265,0.28,0.265,90,-155)"},
    {'4', 0.62f, "0.46,0 0.46,1 0,0.3 0.62,0.3"},
    {'5', 0.58f, "0.54,1 0.08,1 0.04,0.55 (0.3,0.32,0.28,0.32,125,-150)"},
    {'6', 0.60f, "(0.3,0.31,0.29,0.31,0,360)|0.03,0.38 0.38,1"},
    {'7', 0.58f, "0,1 0.58,1 0.18,0"},
    {'8', 0.58f, "(0.29,0.765,0.24,0.235,0,360)|(0.29,0.27,0.29,0.27,0,360)"},
    {'9', 0.60f, "(0.3,0.69,0.29,0.31,0,360)|0.57,0.62 0.22,0"},
    {'.', 0.00f, "0,0 0,0.001"},
    {',', 0.06f, "0.06,0.05 0,-0.16"},
    {':', 0.00f, "0,0 0,0.001|0,0.56 0,0.561"},
    {';', 0.06f, "0.06,0.56 0.06,0.561|0.06,0.05 0,-0.16"},
    {'!', 0.00f, "0,1 0,0.3|0,0 0,0.001"},
    {'?', 0.52f, "(0.26,0.735,0.26,0.265,160,-60) 0.26,0.27|0.26,0 0.26,0.001"},
    {'-', 0.38f, "0,0.44 0.38,0.44"},
    {'+', 0.52f, "0,0.44 0.52,0.44|0.26,0.18 0.26,0.7"},
    {'=', 0.50f, "0,0.3 0.5,0.3|0,0.58 0.5,0.58"},
    {'/', 0.46f, "0,-0.04 0.46,1.04"},
    {'\'', 0.00f, "0,1 0,0.74"},
    {'"', 0.20f, "0,1 0,0.74|0.2,1 0.2,0.74"},
    {'(', 0.20f, "(0.36,0.42,0.34,0.66,125,235)"},
    {')', 0.20f, "(-0.16,0.42,0.34,0.66,55,-55)"},
    {'[', 0.22f, "0.22,1.08 0,1.08 0,-0.12 0.22,-0.12"},
    {']', 0.22f, "0,1.08 0.22,1.08 0.22,-0.12 0,-0.12"},
    {'%', 0.70f, "0,0 0.7,1|(0.14,0.82,0.12,0.16,0,360)|(0.56,0.18,0.12,0.16,0,360)"},
    {'#', 0.66f, "0.22,0 0.3,1|0.44,0 0.52,1|0.04,0.33 0.66,0.33|0,0.67 0.62,0.67"},
    {'*', 0.44f, "0.22,1 0.22,0.56|0.02,0.89 0.42,0.67|0.02,0.67 0.42,0.89"},
    {'<', 0.48f, "0.48,0.78 0,0.44 0.48,0.1"},
    {'>', 0.48f, "0,0.78 0.48,0.44 0,0.1"},
    {'_', 0.56f, "0,-0.12 0.56,-0.12"},
    {'^', 0.40f, "0,0.7 0.2,1 0.4,0.7"},
    {'|', 0.00f, "0,1.08 0,-0.12"},
    {'&', 0.64f, "0.66,0 0.16,0.64 (0.29,0.8,0.15,0.2,215,-35) 0.12,0.42 (0.27,0.24,0.25,0.24,150,330) 0.64,0.44"},
};

typedef struct segment { float x0, y0, x1, y1; } segment;
typedef struct glyph {
    float width;
    segment *segments;
    int count;
    bool defined;
} glyph;

static glyph glyphs[128];
static bool glyphs_ready;

static const char *parse_float(const char *s, float *out)
{
    char *end = NULL;
    double v = strtod(s, &end);
    if (end == s) return NULL;
    *out = (float)v;
    return end;
}

static void build_glyph(const glyph_def *def)
{
    float pts[FONT_MAX_POINTS][2];
    segment segs[FONT_MAX_SEGMENTS];
    int nseg = 0, npts = 0;
    const char *s = def->path;
    glyph *g = &glyphs[(unsigned char)def->ch];
    g->width = def->width;
    for (;;) {
        bool end_poly = (*s == '|' || *s == '\0');
        if (end_poly) {
            for (int i = 0; i + 1 < npts && nseg < FONT_MAX_SEGMENTS; ++i)
                segs[nseg++] = (segment){pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1]};
            if (npts == 1 && nseg < FONT_MAX_SEGMENTS)
                segs[nseg++] = (segment){pts[0][0], pts[0][1], pts[0][0], pts[0][1]};
            npts = 0;
            if (*s == '\0') break;
            ++s;
            continue;
        }
        if (*s == ' ') {
            ++s;
            continue;
        }
        if (*s == '(') {
            float v[6];
            ++s;
            for (int i = 0; i < 6; ++i) {
                s = parse_float(s, &v[i]);
                if (!s) return;
                if (*s == ',') ++s;
            }
            if (*s == ')') ++s;
            float span = v[5] - v[4];
            int steps = (int)(fabsf(span) / 9.0f) + 2;
            for (int i = 0; i <= steps && npts < FONT_MAX_POINTS; ++i) {
                float a = (v[4] + span * (float)i / (float)steps) * KB_PI_F / 180.0f;
                pts[npts][0] = v[0] + v[2] * cosf(a);
                pts[npts][1] = v[1] + v[3] * sinf(a);
                ++npts;
            }
            continue;
        }
        float x, y;
        s = parse_float(s, &x);
        if (!s || *s != ',') return;
        s = parse_float(s + 1, &y);
        if (!s) return;
        if (npts < FONT_MAX_POINTS) {
            pts[npts][0] = x;
            pts[npts][1] = y;
            ++npts;
        }
    }
    g->segments = nseg ? malloc((size_t)nseg * sizeof(segment)) : NULL;
    if (nseg && !g->segments) return;
    if (nseg) memcpy(g->segments, segs, (size_t)nseg * sizeof(segment));
    g->count = nseg;
    g->defined = true;
}

static void ensure_glyphs(void)
{
    if (glyphs_ready) return;
    for (size_t i = 0; i < sizeof glyph_defs / sizeof glyph_defs[0]; ++i) build_glyph(&glyph_defs[i]);
    glyphs_ready = true;
}

static const glyph *lookup(unsigned char ch, bool *small)
{
    ensure_glyphs();
    *small = false;
    if (ch >= 'a' && ch <= 'z') {
        *small = true;
        ch = (unsigned char)(ch - 'a' + 'A');
    }
    if (ch >= 128 || !glyphs[ch].defined) return NULL;
    return &glyphs[ch];
}

bool kb_font_supports(const char *text)
{
    bool small;
    if (!text) return false;
    for (; *text; ++text)
        if (!lookup((unsigned char)*text, &small)) return false;
    return true;
}

kb_text_style kb_text_style_make(float size, uint32_t color)
{
    return (kb_text_style){.size = size, .weight = 0.0f, .tracking = 0.0f, .slant = 0.0f,
                           .color = color, .shadow = 0, .shadow_offset = 0.0f,
                           .align = KB_ALIGN_LEFT};
}

static float effective_weight(const kb_text_style *st)
{
    float w = st->weight > 0 ? st->weight : 0.12f;
    /* Keep very small text legible: never thinner than ~1.15 px. */
    if (w * st->size < 1.15f) w = 1.15f / st->size;
    return w;
}

static float glyph_advance(const kb_text_style *st, const glyph *g, bool small)
{
    float scale = small ? 0.78f : 1.0f;
    return (g->width * scale + 0.24f + st->tracking) * st->size + effective_weight(st) * st->size;
}

float kb_text_width(const kb_text_style *st, const char *text)
{
    float w = 0;
    bool small;
    if (!st || !text || st->size <= 0) return 0;
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p) {
        const glyph *g = lookup(*p, &small);
        if (!g) g = lookup('?', &small);
        if (g) w += glyph_advance(st, g, small);
    }
    if (w > 0) w -= (0.24f + st->tracking) * st->size; /* no trailing bearing */
    return w;
}

/* --- glyph mask cache -------------------------------------------------- */

typedef struct cache_entry {
    uint32_t key;
    int w, h, origin_x, origin_y; /* origin = baseline-left pixel within mask */
    uint8_t *mask;
} cache_entry;

static cache_entry cache[CACHE_SLOTS];

void kb_font_cache_clear(void)
{
    for (unsigned i = 0; i < CACHE_SLOTS; ++i) {
        free(cache[i].mask);
        memset(&cache[i], 0, sizeof(cache[i]));
    }
}

static uint32_t make_key(unsigned char ch, bool small, float size, float weight, float slant)
{
    uint32_t s = (uint32_t)(size * 4.0f + 0.5f) & 0xfffu;
    uint32_t w = (uint32_t)(weight * 200.0f + 0.5f) & 0x3fu;
    uint32_t k = (uint32_t)(slant * 20.0f + 10.5f) & 0x1fu;
    return ((uint32_t)ch) | ((small ? 1u : 0u) << 7) | (s << 8) | (w << 20) | (k << 26) | (1u << 31);
}

static const cache_entry *rasterize(const glyph *g, unsigned char ch, bool small, float size,
                                    float weight, float slant)
{
    uint32_t key = make_key(ch, small, size, weight, slant);
    uint32_t slot = (key * 2654435761u) % CACHE_SLOTS;
    cache_entry *e = &cache[slot];
    if (e->key == key && e->mask) return e;
    free(e->mask);
    memset(e, 0, sizeof(*e));
    float scale = (small ? 0.78f : 1.0f) * size;
    float half = weight * size * 0.5f;
    float top = 1.14f * scale + half + 1.0f, bottom = 0.3f * scale + half + 1.0f;
    float left = half + 1.0f + (slant < 0 ? -slant * bottom : 0);
    float right = g->width * scale + half + 1.0f + (slant > 0 ? slant * top : 0);
    int w = (int)ceilf(left + right) + 1, h = (int)ceilf(top + bottom) + 1;
    if (w <= 0 || h <= 0 || w > 2048 || h > 2048) return NULL;
    e->mask = calloc((size_t)w * (size_t)h, 1);
    if (!e->mask) return NULL;
    e->key = key;
    e->w = w;
    e->h = h;
    e->origin_x = (int)ceilf(left);
    e->origin_y = (int)ceilf(top);
    /* Transform segments into mask pixel space. */
    segment local[FONT_MAX_SEGMENTS];
    int n = g->count < FONT_MAX_SEGMENTS ? g->count : FONT_MAX_SEGMENTS;
    for (int i = 0; i < n; ++i) {
        const segment *s = &g->segments[i];
        float y0 = s->y0 * scale, y1 = s->y1 * scale;
        local[i].x0 = (float)e->origin_x + s->x0 * scale + slant * y0;
        local[i].y0 = (float)e->origin_y - y0;
        local[i].x1 = (float)e->origin_x + s->x1 * scale + slant * y1;
        local[i].y1 = (float)e->origin_y - y1;
    }
    for (int py = 0; py < h; ++py) {
        float fy = (float)py + 0.5f;
        for (int px = 0; px < w; ++px) {
            float fx = (float)px + 0.5f, best = 1e9f;
            for (int i = 0; i < n; ++i) {
                const segment *s = &local[i];
                float vx = s->x1 - s->x0, vy = s->y1 - s->y0, wx = fx - s->x0, wy = fy - s->y0;
                float len2 = vx * vx + vy * vy, t = 0;
                if (len2 > 1e-9f) {
                    t = (wx * vx + wy * vy) / len2;
                    if (t < 0) t = 0;
                    if (t > 1) t = 1;
                }
                float dx = wx - vx * t, dy = wy - vy * t, d2 = dx * dx + dy * dy;
                if (d2 < best) best = d2;
            }
            float cov = half + 0.5f - sqrtf(best);
            if (cov <= 0) continue;
            if (cov > 1) cov = 1;
            e->mask[(size_t)py * (size_t)w + (size_t)px] = (uint8_t)(cov * 255.0f + 0.5f);
        }
    }
    return e;
}

static float draw_run(kb_canvas *c, const kb_text_style *st, float x, float baseline,
                      const char *text, uint32_t color, float weight)
{
    float pen = x;
    bool small;
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p) {
        const glyph *g = lookup(*p, &small);
        unsigned char ch = *p;
        if (!g) {
            g = lookup('?', &small);
            ch = '?';
        }
        if (!g) continue;
        if (g->count > 0) {
            float size = floorf(st->size * 4.0f + 0.5f) / 4.0f;
            const cache_entry *e = rasterize(g, ch, small, size, weight, st->slant);
            if (e) {
                int ox = (int)floorf(pen + 0.5f) - e->origin_x;
                int oy = (int)floorf(baseline + 0.5f) - e->origin_y;
                for (int my = 0; my < e->h; ++my) {
                    int py = oy + my;
                    if (py < c->clip_y0 || py >= c->clip_y1) continue;
                    const uint8_t *row = e->mask + (size_t)my * (size_t)e->w;
                    for (int mx = 0; mx < e->w; ++mx) {
                        if (!row[mx]) continue;
                        kb_canvas_blend(c, ox + mx, py, color, (float)row[mx] / 255.0f);
                    }
                }
            }
        }
        pen += glyph_advance(st, g, small);
    }
    return pen - x;
}

float kb_text_draw(kb_canvas *c, const kb_text_style *st, float x, float baseline, const char *text)
{
    if (!c || !c->px || !st || !text || st->size < 2.0f || st->size > 600.0f) return 0;
    float width = kb_text_width(st, text), weight = effective_weight(st);
    float half = weight * st->size * 0.5f;
    if (st->align == KB_ALIGN_CENTER) x -= width * 0.5f;
    else if (st->align == KB_ALIGN_RIGHT) x -= width;
    x += half; /* strokes are centered on glyph lines: keep ink inside x */
    if (st->shadow) {
        float off = st->shadow_offset > 0 ? st->shadow_offset : fmaxf(1.0f, st->size * 0.06f);
        (void)draw_run(c, st, x + off, baseline + off, text, st->shadow, weight);
    }
    (void)draw_run(c, st, x, baseline, text, st->color, weight);
    return width;
}

int kb_text_draw_wrapped(kb_canvas *c, const kb_text_style *st, float x, float baseline,
                         float max_width, float line_height, const char *text)
{
    char line[512];
    int lines = 0;
    size_t len = 0;
    if (!c || !st || !text) return 0;
    const char *p = text;
    while (*p) {
        /* Next word including its leading spaces. */
        const char *word = p;
        while (*p == ' ') ++p;
        const char *wstart = p;
        while (*p && *p != ' ' && *p != '\n') ++p;
        size_t wlen = (size_t)(p - wstart);
        char candidate[512];
        if (len + 1 + wlen >= sizeof candidate) wlen = sizeof candidate - len - 2;
        memcpy(candidate, line, len);
        size_t clen = len;
        if (clen) candidate[clen++] = ' ';
        memcpy(candidate + clen, wstart, wlen);
        clen += wlen;
        candidate[clen] = '\0';
        if (len && kb_text_width(st, candidate) > max_width) {
            line[len] = '\0';
            (void)kb_text_draw(c, st, x, baseline + (float)lines * line_height, line);
            ++lines;
            memcpy(line, wstart, wlen);
            len = wlen;
        } else {
            memcpy(line, candidate, clen);
            len = clen;
        }
        (void)word;
        if (*p == '\n') {
            line[len] = '\0';
            (void)kb_text_draw(c, st, x, baseline + (float)lines * line_height, line);
            ++lines;
            len = 0;
            ++p;
        }
    }
    if (len) {
        line[len] = '\0';
        (void)kb_text_draw(c, st, x, baseline + (float)lines * line_height, line);
        ++lines;
    }
    return lines;
}
