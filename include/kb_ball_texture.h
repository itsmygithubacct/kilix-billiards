#ifndef KB_BALL_TEXTURE_H
#define KB_BALL_TEXTURE_H

#include <stdbool.h>
#include <stdint.h>

/* Generates a repeatable equirectangular RGBA livery for ball 0..15: the
 * pole is +Z, number discs sit on the +X/-X equator and stripes wrap the
 * equator.  Pixels use the renderer's R-in-low-byte convention. */
bool kb_ball_texture_generate(uint8_t ball_id,uint32_t *pixels,
                              uint32_t width,uint32_t height);
/* Opaque display color of a ball's main paint (ivory for the cue ball). */
uint32_t kb_ball_color(uint8_t ball_id);

#endif
