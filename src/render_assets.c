#include "kb_render_assets.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char canonical[]="{\"schema\":\"kilix-billiards-render-assets\",\"version\":1,\"contract\":\"immutable-canonical\",\"geometry\":{\"provider\":\"kilix-render-3d\",\"cooked_meshes\":[],\"procedural_meshes\":[\"cube\",\"quad\",\"sphere\"]},\"materials\":[\"cloth\",\"cue\",\"guide\",\"pocket\",\"rail-wood\",\"shadow\",\"ui-dark\",\"ui-light\"],\"material_response\":{\"cloth\":{\"roughness\":0.95,\"specular\":0.02},\"wood\":{\"roughness\":0.55,\"specular\":0.22},\"balls\":{\"roughness\":0.18,\"specular\":0.72},\"cue\":{\"roughness\":0.38,\"specular\":0.42}},\"textures\":{\"generated\":[\"ball-atlas\",\"help\",\"hud\",\"settings\"],\"files\":[]},\"shaders\":{\"provider\":\"kilix-render-3d\",\"profile\":\"opengl-3.3-core\",\"storage\":\"embedded-provider-source\"},\"provenance\":\"assets/graphics/PROVENANCE.md\"}\n";
bool kb_render_assets_v1_parse(const char*b,size_t n){return b&&n==sizeof canonical-1u&&memcmp(b,canonical,n)==0;}
bool kb_render_assets_v1_load(const char*path){FILE*f;if(!path||(f=fopen(path,"rb"))==NULL)return false;char*b=malloc(sizeof canonical);size_t n=b?fread(b,1,sizeof canonical,f):0;bool ok=b&&n==sizeof canonical-1u&&feof(f)&&kb_render_assets_v1_parse(b,n);free(b);fclose(f);return ok;}
