#include "kb_render_assets.h"
#include <assert.h>
#include <stdio.h>
int main(void){assert(kb_render_assets_v1_load("content/render-assets-v1.json"));assert(!kb_render_assets_v1_load("content/physics-v1.json"));puts("render asset manifest passed");return 0;}
