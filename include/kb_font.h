#ifndef KB_FONT_H
#define KB_FONT_H

/*
 * Original scalable stroke font used for every piece of game text.  Glyphs
 * are authored as polylines and arcs on a cap-height-1 grid and rasterized as
 * anti-aliased round-capped strokes, so text stays crisp at any size on both
 * renderers.  Lowercase letters are drawn as small capitals.
 */

#include "kb_canvas.h"

#include <stdbool.h>

typedef enum kb_text_align { KB_ALIGN_LEFT = 0, KB_ALIGN_CENTER, KB_ALIGN_RIGHT } kb_text_align;

typedef struct kb_text_style {
    float size;      /* cap height in pixels */
    float weight;    /* stroke width relative to cap height, 0 = default */
    float tracking;  /* extra letter spacing relative to cap height */
    float slant;     /* horizontal shear, 0 = upright */
    uint32_t color;
    uint32_t shadow; /* 0 = none */
    float shadow_offset;
    kb_text_align align;
} kb_text_style;

kb_text_style kb_text_style_make(float size, uint32_t color);
/* Width in pixels of a single line of text (no wrapping). */
float kb_text_width(const kb_text_style *style, const char *text);
/* Draws text with its baseline at y; returns the advance width. */
float kb_text_draw(kb_canvas *canvas, const kb_text_style *style, float x, float baseline,
                   const char *text);
/* Word-wrapped paragraph; returns the number of lines drawn. */
int kb_text_draw_wrapped(kb_canvas *canvas, const kb_text_style *style, float x, float baseline,
                         float max_width, float line_height, const char *text);
/* True when every byte of text has a glyph (space counts). */
bool kb_font_supports(const char *text);
void kb_font_cache_clear(void);

#endif
