#include "kb_ball_texture.h"
#include <assert.h>
#include <stdint.h>

int main(void)
{enum{W=64,H=32};uint32_t solid[W*H],stripe[W*H],eight[W*H];assert(kb_ball_texture_generate(1,solid,W,H));assert(kb_ball_texture_generate(9,stripe,W,H));assert(kb_ball_texture_generate(8,eight,W,H));assert(!kb_ball_texture_generate(16,solid,W,H));assert(!kb_ball_texture_generate(1,solid,8,H));assert(solid[2u*W+2u]!=stripe[2u*W+2u]);assert(solid[(H/2u)*W+2u]==stripe[(H/2u)*W+2u]);assert(eight[2u*W+2u]!=solid[2u*W+2u]);assert(solid[(H/2u)*W+W/4u]!=solid[(H/2u)*W+2u]);return 0;}
