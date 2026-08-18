#include "kb_game.h"

#include "kb_render.h"
#include "kilix_game_runtime.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>

typedef struct kb_live_game {
    kb_physics_world world;
    kb_match match;
    uint32_t *color;
    float *depth;
    unsigned width, height;
    double aim;
    double power;
    double spin_x, spin_y;
    bool charging;
    bool shot_active;
} kb_live_game;

static bool live_start(kilix_game_host *host,void *user) {
    kb_live_game *game=user; size_t count;
    (void)host;
    game->width=640; game->height=400; count=(size_t)game->width*game->height;
    game->color=calloc(count,sizeof(*game->color));
    game->depth=malloc(count*sizeof(*game->depth));
    game->aim=0.25; game->power=0.25;
    return game->color!=NULL&&game->depth!=NULL&&
           kb_game_begin(&game->world,&game->match,UINT64_C(1337));
}

static void fire(kb_live_game *game) {
    kb_shot_command_v1 command;
    if(game->shot_active||!kb_shot_from_ui(game->aim,game->power,
       game->spin_x,game->spin_y,0.0,12000,&command)) return;
    if(kb_game_apply_shot(&game->world,&game->match,&command)) game->shot_active=true;
}

static void live_event(kilix_game_host *host,void *user,const kittyin_event *event) {
    kb_live_game *game=user; const kittykb_event *key;
    if(event->kind==KITTYIN_EVENT_FOCUS&&!event->data.focus.focused){game->charging=false;return;}
    if(event->kind!=KITTYIN_EVENT_KEY)return;
    key=&event->data.key;
    if(key->action==KITTYKB_ACTION_RELEASE){
        if(key->key==' '&&game->charging){game->charging=false;fire(game);} return;
    }
    if(key->action!=KITTYKB_ACTION_PRESS&&key->action!=KITTYKB_ACTION_REPEAT)return;
    if(key->key=='q'||key->key=='Q'||key->key==KITTYKB_KEY_ESCAPE){kilix_game_host_request_stop(host);return;}
    if(game->shot_active)return;
    if(key->key==KITTYKB_KEY_LEFT||key->key=='a'||key->key=='A')game->aim-=0.0025;
    else if(key->key==KITTYKB_KEY_RIGHT||key->key=='d'||key->key=='D')game->aim+=0.0025;
    else if(key->key==KITTYKB_KEY_UP)game->power=fmin(1.0,game->power+0.03);
    else if(key->key==KITTYKB_KEY_DOWN)game->power=fmax(0.05,game->power-0.03);
    else if(key->key=='j'||key->key=='J')game->spin_x=fmax(-0.9,game->spin_x-0.1);
    else if(key->key=='l'||key->key=='L')game->spin_x=fmin(0.9,game->spin_x+0.1);
    else if(key->key=='i'||key->key=='I')game->spin_y=fmin(0.9,game->spin_y+0.1);
    else if(key->key=='k'||key->key=='K')game->spin_y=fmax(-0.9,game->spin_y-0.1);
    else if(key->key==' ')game->charging=true;
}

static bool live_step(kilix_game_host *host,void *user,double step_seconds) {
    kb_live_game *game=user; (void)host; (void)step_seconds;
    if(game->charging) game->power=fmin(1.0,game->power+0.004);
    if(!game->shot_active)return true;
    if(!kb_physics_step(&game->world)||!kb_game_forward_events(&game->world,&game->match))return false;
    if(kb_physics_all_sleeping(&game->world)){
        if(!kb_match_finish_shot(&game->match))return false;
        game->shot_active=false; game->power=0.25;
        if(game->match.phase==KB_PHASE_BALL_IN_HAND){
            kb_physics_ball_set(&game->world,0,(kb_vec3){0,-0.64,game->world.profile.ball_radius});
            game->match.phase=KB_PHASE_AIM;
        }
    }
    return true;
}

static bool live_render(kilix_game_host *host,void *user,double alpha) {
    kb_live_game *game=user; (void)alpha;
    if(!kb_render_table_rgba(&game->world,game->color,game->depth,game->width,game->height))return false;
    return kittyts_present(kilix_game_host_terminal(host),(const uint8_t *)game->color,
                           (int)game->width,(int)game->height);
}

static void live_stop(kilix_game_host *host,void *user) {
    kb_live_game *game=user; (void)host; free(game->depth);free(game->color);
    game->depth=NULL;game->color=NULL;
}

int kb_terminal_run(void) {
    kb_live_game game={0}; kilix_game_host host; kilix_game_host_options options;
    kilix_game_host_callbacks callbacks={live_start,live_event,live_step,live_render,live_stop};
    kilix_game_host_options_init(&options);
    options.clock.step_ns=INT64_C(1000000000)/KB_PHYSICS_HZ;
    options.clock.max_steps_per_frame=16; options.terminal.framebuffer.min_width=640;
    options.terminal.framebuffer.min_height=400; options.terminal.framebuffer.max_width=640;
    options.terminal.framebuffer.max_height=400;
    return kilix_game_host_run(&host,&options,&callbacks,&game);
}
