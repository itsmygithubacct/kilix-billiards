#include "kb_render_assets.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){char bytes[1024];FILE*f=fopen("content/render-assets-v1.json","rb");assert(f);size_t n=fread(bytes,1,sizeof bytes,f);assert(feof(f)&&fclose(f)==0);assert(kb_render_assets_v1_parse(bytes,n));assert(kb_render_assets_v1_load("content/render-assets-v1.json"));bytes[0]='[';assert(!kb_render_assets_v1_parse(bytes,n));assert(!kb_render_assets_v1_parse(bytes,n-1));assert(!kb_render_assets_v1_load("content/physics-v1.json"));puts("render asset manifest passed");return 0;}
