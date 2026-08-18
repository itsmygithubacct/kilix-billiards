#include "kb_profile.h"
#include "kb_game.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){kb_physics_profile p,d=kb_physics_default_profile();kb_physics_world world;kb_match match;char e[96];const char*bad="{\"schema\":\"kilix-billiards-physics\",\"version\":2,\"units\":\"SI\"}";assert(kb_physics_profile_load("content/physics-v1.json",&p,e,sizeof e));assert(kb_physics_profile_hash(&p)==kb_physics_profile_hash(&d));assert(p.ball_radius==d.ball_radius&&p.sleep_ticks==d.sleep_ticks);assert(kb_game_begin_profile(&world,&match,99,&p));assert(kb_physics_profile_hash(&world.profile)==kb_physics_profile_hash(&p));assert(kb_game_begin_profile(&world,&match,100,&world.profile));assert(match.rack_seed==100&&kb_physics_profile_hash(&world.profile)==kb_physics_profile_hash(&p));assert(!kb_physics_profile_parse_json(bad,strlen(bad),&p,e,sizeof e));assert(strstr(e,"version"));puts("profile tests passed");return 0;}
