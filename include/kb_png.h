#ifndef KB_PNG_H
#define KB_PNG_H

#include <stdbool.h>
#include <stdint.h>

/* Writes an 8-bit RGB PNG from RGBA pixels (alpha ignored). */
bool kb_png_write_rgb(const char *path, const uint32_t *rgba, unsigned width, unsigned height);

#endif
