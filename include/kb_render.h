#ifndef KB_RENDER_H
#define KB_RENDER_H

#include "kb_physics.h"

#include <stdbool.h>
#include <stdint.h>

bool kb_render_table_rgba(const kb_physics_world *world, uint32_t *color,
                          float *depth, unsigned width, unsigned height);

bool kb_render_table_ppm(const kb_physics_world *world, const char *path,
                         unsigned width, unsigned height);

#endif
