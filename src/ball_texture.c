#include "kb_ball_texture.h"

#include "kb_canvas.h"
#include "kb_font.h"

#include <math.h>
#include <stdio.h>
#include <stddef.h>

#define KB_PI 3.14159265358979323846

/* Classic pool colors (1-7 solids, 8 black, 9-15 matching stripes). */
static const uint8_t ball_rgb[16][3] = {
    {246, 243, 232}, {250, 196, 22}, {28, 72, 182},  {208, 32, 36},  {104, 52, 156}, {244, 112, 24},
    {18, 132, 72},   {128, 24, 34},  {20, 20, 24},   {250, 196, 22}, {28, 72, 182},  {208, 32, 36},
    {104, 52, 156},  {244, 112, 24}, {18, 132, 72},  {128, 24, 34},
};

uint32_t kb_ball_color(uint8_t id)
{
    if (id >= 16u) id = 0;
    return kb_rgb(ball_rgb[id][0], ball_rgb[id][1], ball_rgb[id][2]);
}

static uint32_t ivory(void) { return kb_rgb(246, 243, 232); }

/* Number label rendered once per ball into a small coverage canvas that is
 * then sampled through a gnomonic projection on the sphere. */
static bool make_label(uint8_t id, kb_canvas *label)
{
    char text[4];
    if (!kb_canvas_init(label, 128, 128)) return false;
    kb_canvas_clear(label, 0);
    (void)snprintf(text, sizeof text, "%u", (unsigned)id);
    kb_text_style st = kb_text_style_make(id >= 10 ? 46.0f : 54.0f, kb_rgb(255, 255, 255));
    st.weight = 0.17f;
    st.tracking = -0.06f;
    st.align = KB_ALIGN_CENTER;
    (void)kb_text_draw(label, &st, 64.0f, 64.0f + st.size * 0.5f, text);
    return true;
}

static float label_coverage(const kb_canvas *label, double a, double b)
{
    /* a,b in tangent units; the label canvas spans [-0.5, 0.5]. */
    double fx = (a / 1.0 + 0.5) * 128.0 - 0.5, fy = (0.5 - b / 1.0) * 128.0 - 0.5;
    int x0 = (int)floor(fx), y0 = (int)floor(fy);
    double tx = fx - x0, ty = fy - y0;
    double sum = 0;
    for (int dy = 0; dy < 2; ++dy)
        for (int dx = 0; dx < 2; ++dx) {
            int x = x0 + dx, y = y0 + dy;
            if (x < 0 || y < 0 || x >= 128 || y >= 128) continue;
            double w = (dx ? tx : 1 - tx) * (dy ? ty : 1 - ty);
            sum += w * (double)(label->px[(size_t)y * 128u + (size_t)x] >> 24u) / 255.0;
        }
    return (float)sum;
}

static void accumulate(double acc[3], uint32_t c, double w)
{
    acc[0] += w * (double)(c & 255u);
    acc[1] += w * (double)((c >> 8u) & 255u);
    acc[2] += w * (double)((c >> 16u) & 255u);
}

bool kb_ball_texture_generate(uint8_t id, uint32_t *p, uint32_t w, uint32_t h)
{
    kb_canvas label = {0};
    if (!p || id >= 16u || w < 32u || h < 16u) return false;
    bool has_label = id != 0 && make_label(id, &label);
    uint32_t base = kb_ball_color(id), white = ivory();
    bool stripe = id >= 9u;
    const double disc = 0.43;      /* angular radius of the number disc */
    const double band = 0.50;      /* stripe half-height (|z| < band) */
    const int ss = 3;              /* supersampling per axis */
    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            double acc[3] = {0, 0, 0};
            for (int sy = 0; sy < ss; ++sy)
                for (int sx = 0; sx < ss; ++sx) {
                    double u = ((double)x + ((double)sx + 0.5) / ss) / (double)w;
                    double v = ((double)y + ((double)sy + 0.5) / ss) / (double)h;
                    double theta = u * 2.0 * KB_PI, phi = v * KB_PI;
                    double dx = sin(phi) * cos(theta), dy = sin(phi) * sin(theta), dz = cos(phi);
                    uint32_t c = base;
                    if (stripe) c = fabs(dz) < band ? base : white;
                    if (id == 0) {
                        /* Six tiny marks make cue-ball spin readable. */
                        static const double marks[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0},
                                                           {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
                        for (int m = 0; m < 6; ++m) {
                            double d = dx * marks[m][0] + dy * marks[m][1] + dz * marks[m][2];
                            if (d > cos(0.085)) c = kb_rgb(196, 36, 40);
                        }
                    } else if (has_label) {
                        for (int face = 0; face < 2; ++face) {
                            double cx = face ? -1.0 : 1.0;
                            double dotc = dx * cx;
                            if (dotc <= cos(disc)) continue;
                            c = white;
                            /* Tangent basis: e1 around the equator, e2 toward +z. */
                            double a = (dy * (face ? -1.0 : 1.0)) / dotc, b = dz / dotc;
                            double scale = 1.0 / (2.0 * tan(disc) * 0.92);
                            float cov = label_coverage(&label, a * scale, b * scale);
                            if (cov > 0) c = kb_color_mix(c, kb_rgb(16, 16, 20), cov);
                        }
                    }
                    accumulate(acc, c, 1.0);
                }
            double n = (double)(ss * ss);
            p[(size_t)y * w + x] = kb_rgb((unsigned)(acc[0] / n + 0.5), (unsigned)(acc[1] / n + 0.5),
                                          (unsigned)(acc[2] / n + 0.5));
        }
    }
    kb_canvas_free(&label);
    return true;
}
