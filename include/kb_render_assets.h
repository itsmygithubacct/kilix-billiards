#ifndef KB_RENDER_ASSETS_H
#define KB_RENDER_ASSETS_H
#include <stdbool.h>
#include <stddef.h>
bool kb_render_assets_v1_parse(const char *bytes,size_t size);
bool kb_render_assets_v1_load(const char *path);
#endif
