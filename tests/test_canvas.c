#include "kb_canvas.h"
#include "kb_font.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned alpha_at(const kb_canvas *c, int x, int y)
{
    return (unsigned)(c->px[(size_t)y * (size_t)c->width + (size_t)x] >> 24u);
}

static void write_ppm(const kb_canvas *c, const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", c->width, c->height);
    for (size_t i = 0; i < (size_t)c->width * (size_t)c->height; ++i) {
        uint32_t p = c->px[i];
        unsigned a = p >> 24u;
        unsigned char rgb[3];
        for (unsigned k = 0; k < 3; ++k) rgb[k] = (unsigned char)((((p >> (k * 8u)) & 255u) * a + 24u * (255u - a)) / 255u);
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

static void test_primitives(void)
{
    kb_canvas c;
    assert(kb_canvas_init(&c, 64, 48));
    kb_canvas_clear(&c, 0);
    kb_canvas_fill_rect(&c, 10, 10, 10, 10, kb_rgb(255, 0, 0));
    assert(c.px[15 * 64 + 15] == kb_rgb(255, 0, 0));
    assert(alpha_at(&c, 5, 5) == 0);
    kb_canvas_fill_circle(&c, 40, 24, 6, kb_rgb(0, 255, 0));
    assert(alpha_at(&c, 40, 24) == 255);
    assert(alpha_at(&c, 40, 10) == 0);
    /* Anti-aliased edge produces partial coverage. */
    kb_canvas_clear(&c, 0);
    kb_canvas_fill_rect(&c, 10.5f, 10, 4, 4, kb_rgb(255, 255, 255));
    assert(alpha_at(&c, 10, 11) > 100 && alpha_at(&c, 10, 11) < 160);
    /* Clipping. */
    kb_canvas_clear(&c, 0);
    kb_canvas_set_clip(&c, 0, 0, 20, 20);
    kb_canvas_fill_rect(&c, 0, 0, 64, 48, kb_rgb(1, 2, 3));
    assert(alpha_at(&c, 19, 19) == 255 && alpha_at(&c, 20, 20) == 0);
    kb_canvas_reset_clip(&c);
    /* Robust against non-finite input. */
    kb_canvas_line(&c, 0.0f / 0.0f, 0, 10, 10, 2, kb_rgb(1, 1, 1));
    kb_canvas_fill_round_rect(&c, -100, -100, 1000, 1000, 30, kb_rgba(0, 0, 0, 128));
    /* Composite onto an opaque target. */
    {
        uint32_t target[64 * 48];
        for (size_t i = 0; i < 64u * 48u; ++i) target[i] = kb_rgb(200, 0, 0);
        kb_canvas_clear(&c, 0);
        kb_canvas_fill_rect(&c, 0, 0, 1, 1, kb_rgba(0, 0, 255, 128));
        kb_canvas_composite(target, 64, 48, &c);
        assert((target[0] & 255u) > 90 && (target[0] & 255u) < 110);
        assert(((target[0] >> 16u) & 255u) > 120);
        assert(target[1] == kb_rgb(200, 0, 0));
    }
    kb_canvas_free(&c);
}

static void test_font(const char *dump)
{
    kb_canvas c;
    kb_text_style st = kb_text_style_make(20, kb_rgb(255, 255, 255));
    assert(kb_font_supports("KILIX BILLIARDS 0123456789 .,:;!?-+=/()[]%#*<>_'\"&"));
    assert(kb_font_supports("small caps work"));
    assert(!kb_font_supports("\x01"));
    float w1 = kb_text_width(&st, "I"), w2 = kb_text_width(&st, "WWW");
    assert(w1 >= 0 && w2 > w1 * 3);
    assert(kb_text_width(&st, "") == 0);
    assert(kb_canvas_init(&c, 900, 520));
    kb_canvas_clear(&c, 0);
    float w = kb_text_draw(&c, &st, 10, 40, "HELLO");
    assert(w > 50);
    unsigned ink = 0;
    for (int y = 0; y < 60; ++y)
        for (int x = 0; x < 200; ++x) ink += alpha_at(&c, x, y) > 0;
    assert(ink > 100);
    if (dump) {
        static const char *lines[] = {
            "ABCDEFGHIJKLM", "NOPQRSTUVWXYZ", "0123456789 .,:;!? -+=/ ()[] %#*<>_&",
            "The Quick Brown Fox Jumps Over 8 Balls!",
        };
        kb_canvas_clear(&c, kb_rgb(12, 30, 22));
        float y = 70;
        for (size_t i = 0; i < 4; ++i) {
            kb_text_style big = kb_text_style_make(i < 3 ? 44.0f : 28.0f, kb_rgb(245, 236, 210));
            big.shadow = kb_rgba(0, 0, 0, 160);
            kb_text_draw(&c, &big, 20, y, lines[i]);
            y += i < 3 ? 70.0f : 50.0f;
        }
        float sizes[] = {8, 10, 12, 14, 18};
        for (size_t i = 0; i < 5; ++i) {
            kb_text_style s = kb_text_style_make(sizes[i], kb_rgb(255, 255, 255));
            kb_text_draw(&c, &s, 20, y, "PLAYER 1  SOLIDS  Power 75%  Ball in hand: place the cue ball");
            y += sizes[i] * 1.9f;
        }
        kb_text_style title = kb_text_style_make(64, kb_rgb(240, 196, 80));
        title.weight = 0.16f;
        title.slant = 0.12f;
        title.align = KB_ALIGN_CENTER;
        title.shadow = kb_rgba(0, 0, 0, 200);
        kb_text_draw(&c, &title, 600, 500, "KILIX");
        kb_canvas_fill_round_rect(&c, 700, 380, 180, 50, 12, kb_rgba(20, 20, 30, 220));
        kb_canvas_stroke_round_rect(&c, 700, 380, 180, 50, 12, 2, kb_rgb(240, 196, 80));
        kb_canvas_ring(&c, 640, 300, 20, 3, kb_rgb(255, 255, 255));
        kb_canvas_line(&c, 700, 300, 850, 340, 3, kb_rgb(255, 220, 90));
        kb_canvas_triangle(&c, 860, 300, 890, 320, 860, 340, kb_rgb(90, 200, 255));
        write_ppm(&c, dump);
    }
    kb_canvas_free(&c);
    kb_font_cache_clear();
}

int main(int argc, char **argv)
{
    test_primitives();
    test_font(argc > 1 ? argv[1] : NULL);
    puts("canvas and font tests passed");
    return 0;
}
