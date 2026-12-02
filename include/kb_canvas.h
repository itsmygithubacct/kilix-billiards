#ifndef KB_CANVAS_H
#define KB_CANVAS_H

/*
 * Backend-neutral 2D overlay canvas.  Pixels are 32-bit RGBA with red in the
 * least significant byte (the kilix-render-3d convention) and straight
 * (non-premultiplied) alpha.  Every primitive is anti-aliased by analytic
 * coverage, so menus and the HUD look the same on the scalar Kitty renderer
 * and the native GL renderer.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct kb_canvas {
    uint32_t *px;
    int width, height;
    int clip_x0, clip_y0, clip_x1, clip_y1; /* half-open */
    bool owned;
} kb_canvas;

typedef struct kb_image {
    uint32_t *px; /* RGBA, straight alpha */
    int width, height;
} kb_image;

static inline uint32_t kb_rgba(unsigned r, unsigned g, unsigned b, unsigned a)
{
    return (uint32_t)(r & 255u) | ((uint32_t)(g & 255u) << 8u) |
           ((uint32_t)(b & 255u) << 16u) | ((uint32_t)(a & 255u) << 24u);
}
static inline uint32_t kb_rgb(unsigned r, unsigned g, unsigned b)
{
    return kb_rgba(r, g, b, 255u);
}
uint32_t kb_color_alpha(uint32_t color, float alpha_scale);
uint32_t kb_color_mix(uint32_t a, uint32_t b, float t);
uint32_t kb_color_scale(uint32_t color, float k);

bool kb_canvas_init(kb_canvas *canvas, int width, int height);
void kb_canvas_wrap(kb_canvas *canvas, uint32_t *pixels, int width, int height);
void kb_canvas_free(kb_canvas *canvas);
void kb_canvas_clear(kb_canvas *canvas, uint32_t color);
void kb_canvas_set_clip(kb_canvas *canvas, int x, int y, int w, int h);
void kb_canvas_reset_clip(kb_canvas *canvas);

/* Source-over blend of one pixel with the given coverage in [0,1]. */
void kb_canvas_blend(kb_canvas *canvas, int x, int y, uint32_t color, float coverage);

void kb_canvas_fill_rect(kb_canvas *c, float x, float y, float w, float h, uint32_t color);
void kb_canvas_fill_round_rect(kb_canvas *c, float x, float y, float w, float h,
                               float radius, uint32_t color);
void kb_canvas_stroke_round_rect(kb_canvas *c, float x, float y, float w, float h,
                                 float radius, float thickness, uint32_t color);
/* Vertical gradient from top to bottom inside a rounded rectangle. */
void kb_canvas_gradient_round_rect(kb_canvas *c, float x, float y, float w, float h,
                                   float radius, uint32_t top, uint32_t bottom);
void kb_canvas_fill_circle(kb_canvas *c, float cx, float cy, float r, uint32_t color);
void kb_canvas_ring(kb_canvas *c, float cx, float cy, float r, float thickness,
                    uint32_t color);
void kb_canvas_line(kb_canvas *c, float x0, float y0, float x1, float y1,
                    float thickness, uint32_t color);
void kb_canvas_triangle(kb_canvas *c, float x0, float y0, float x1, float y1,
                        float x2, float y2, uint32_t color);
/* Soft radial glow: alpha falls off smoothly from the center to radius. */
void kb_canvas_glow(kb_canvas *c, float cx, float cy, float radius, uint32_t color);
/* Darkens the canvas edges (used behind menus). */
void kb_canvas_vignette(kb_canvas *c, float strength);

/* Bilinear, alpha-blended blit of an image into a destination rectangle. */
void kb_canvas_blit(kb_canvas *c, const kb_image *image, float x, float y, float w,
                    float h, float opacity);
/* Cover-fit an image into the whole canvas (crop to aspect), opaque. */
void kb_canvas_blit_cover(kb_canvas *c, const kb_image *image, float opacity);

/* Source-over composite of an overlay canvas onto an opaque RGBA target. */
void kb_canvas_composite(uint32_t *target, int width, int height, const kb_canvas *overlay);

bool kb_image_load_png(const char *path, kb_image *image);
void kb_image_free(kb_image *image);

#endif
