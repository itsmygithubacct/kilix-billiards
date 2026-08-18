#include "kb_game.h"

#include "kb_audio.h"
#include "kb_audio_runtime.h"
#include "kb_camera.h"
#include "kb_controller.h"
#include "kb_persist.h"
#include "kb_pointer.h"
#include "kb_paths.h"
#include "kb_profile.h"
#include "kb_render.h"
#include "kb_ui.h"
#include "kb_input_adapter.h"
#include "kilix_game_audio.h"
#include "kilix_game_runtime.h"

#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct kb_live_game {
    kb_physics_world world;
    kb_runtime_content content;
    kb_match match;
    uint32_t *color;
    float *depth;
    kb_renderer *renderer;
    unsigned width, height;
    double aim;
    double power;
    double spin_x, spin_y,elevation;
    kb_controller controller;
    kb_pointer pointer;
    bool shot_active;
    bool practice;
    bool overhead;
    kb_camera camera;
    bool show_controls;
    bool placing_cue;
    uint8_t called_pocket;
    kb_vec3 cue_candidate;
    kb_settings settings;
    kilixstate_store settings_store,match_store;
    bool settings_store_ready,match_store_ready,settings_save_blocked,save_blocked;
    kilix_game_audio audio;
    kb_audio_frame audio_frame;
    bool audio_ready;
    kb_audio_runtime_diagnostics audio_diagnostics;
    bool audio_diagnostics_reported;
    kb_notice notice;
    kb_input_adapter input;
    char status[96];
} kb_live_game;

static void queue_cue(kb_live_game *game,kb_audio_cue cue,uint16_t gain)
{(void)kb_audio_frame_add_cue(&game->audio_frame,cue,gain,0);}
static void check_audio_diagnostics(kb_live_game*game)
{kb_audio_runtime_diagnostics next=kb_audio_runtime_get_diagnostics();if(game->audio_ready&&!game->audio_diagnostics_reported&&
 kb_notice_audio_diagnostics_changed(game->audio_diagnostics.overflow,game->audio_diagnostics.playback_failed,game->audio_diagnostics.loop_failed,
 next.overflow,next.playback_failed,next.loop_failed)){(void)kb_notice_post(&game->notice,KB_NOTICE_AUDIO_DEGRADED,8000,false);game->audio_diagnostics_reported=true;}game->audio_diagnostics=next;}
static void flush_audio(kb_live_game *game)
{kb_audio_runtime_flush(&game->audio,game->audio_ready,&game->audio_frame);check_audio_diagnostics(game);}

static void persistence_failed(kb_live_game*game,bool*blocked,kb_notice_code code)
{*blocked=true;(void)kb_notice_post(&game->notice,code,0,true);}

static bool save_settings(kb_live_game *game) {
    uint8_t bytes[KB_SETTINGS_ENCODED_SIZE]; size_t size=0;
    bool ok;if(game->settings_save_blocked)return false;ok=game->settings_store_ready&&kb_settings_encode(&game->settings,bytes,sizeof(bytes),&size)&&
           kilixstate_save(&game->settings_store,bytes,size)==KILIXSTATE_OK;if(!ok)persistence_failed(game,&game->settings_save_blocked,KB_NOTICE_SAVE_FAILED);return ok;
}
static void apply_settings(kb_live_game*game){kb_camera_set_reduced_motion(&game->camera,game->settings.reduced_motion);if(game->audio_ready){float effects=(float)game->settings.effects_volume/100.0f;kilix_game_audio_set_bus(&game->audio,KILIX_GAME_AUDIO_BUS_MASTER,game->settings.muted?0.0f:(float)game->settings.master_volume/100.0f);kilix_game_audio_set_bus(&game->audio,KILIX_GAME_AUDIO_BUS_SFX,effects);kilix_game_audio_set_bus(&game->audio,KILIX_GAME_AUDIO_BUS_UI,effects);kilix_game_audio_set_bus(&game->audio,KILIX_GAME_AUDIO_BUS_AMBIENCE,effects*.45f);kilix_game_audio_set_bus(&game->audio,KILIX_GAME_AUDIO_BUS_MUSIC,effects*.35f);}}

static bool save_match(kb_live_game *game) {
    uint8_t bytes[KB_MATCH_SAVE_MAX_SIZE]; size_t size=0;
    if(!game->match_store_ready||game->save_blocked||game->practice||game->shot_active)return false;
    bool ok=kb_match_save_encode_content(&game->match,&game->world,&game->content,bytes,sizeof(bytes),&size)&&
           kilixstate_save(&game->match_store,bytes,size)==KILIXSTATE_OK;if(!ok)persistence_failed(game,&game->save_blocked,KB_NOTICE_SAVE_FAILED);return ok;
}

static bool cue_position_valid(const kb_live_game *game,kb_vec3 position) {
    double xy[KB_BALL_COUNT][2]={{0}}; uint16_t mask=0; unsigned i;
    for(i=1;i<KB_BALL_COUNT;++i)if(game->world.balls[i].active&&!game->world.balls[i].pocketed){
        xy[i][0]=game->world.balls[i].position.x;xy[i][1]=game->world.balls[i].position.y;
        mask|=(uint16_t)(UINT16_C(1)<<i);
    }
    return kb_ball_in_hand_position_valid(position.x,position.y,game->world.profile.ball_radius,
        game->world.profile.table_half_width,game->world.profile.table_half_length,xy,mask);
}

static void begin_ball_in_hand(kb_live_game *game) {
    game->cue_candidate=(kb_vec3){0,-0.64,game->world.profile.ball_radius};
    if(!cue_position_valid(game,game->cue_candidate))
        game->cue_candidate=(kb_vec3){0,0,game->world.profile.ball_radius};
    kb_physics_ball_set(&game->world,0,game->cue_candidate);
    game->placing_cue=true;
}

static bool live_resize(kb_live_game *game,unsigned width,unsigned height) {
    size_t count;uint32_t *color;float *depth;kb_renderer *renderer;
    if(!game||width<64||height<64||(size_t)width>SIZE_MAX/(size_t)height)return false;
    count=(size_t)width*height;color=calloc(count,sizeof(*color));depth=malloc(count*sizeof(*depth));
    renderer=kb_renderer_create(width,height);
    if(!color||!depth||!renderer){free(color);free(depth);kb_renderer_destroy(renderer);return false;}
    free(game->color);free(game->depth);kb_renderer_destroy(game->renderer);
    game->color=color;game->depth=depth;game->renderer=renderer;game->width=width;game->height=height;return true;
}

static bool live_start(kilix_game_host *host,void *user) {
    kb_live_game *game=user; size_t loaded=0; uint8_t bytes[KB_MATCH_SAVE_MAX_SIZE];int pixel_width,pixel_height;
    kilix_game_audio_options audio_options; char audio_error[128],data_root[4096]={0}; kilixstate_result result;
    pixel_width=kittyts_width(kilix_game_host_terminal(host));pixel_height=kittyts_height(kilix_game_host_terminal(host));
    if(pixel_width<64)pixel_width=640;
    if(pixel_height<64)pixel_height=400;
    game->aim=0.25; game->power=0.25;
    kb_controller_init(&game->controller);
    kb_input_adapter_init(&game->input);
    kb_pointer_init(&game->pointer);
    kb_pointer_set_table_bounds(&game->pointer,game->content.physics.table_half_width,
                                game->content.physics.table_half_length);
    kb_camera_init(&game->camera);
    game->camera.target[0]=0.0;game->camera.target[1]=0.0;game->camera.target[2]=0.0;
    game->camera.distance=3.18;game->camera.yaw=2.225;game->camera.pitch=0.546;
    kb_camera_update(&game->camera,0.0);
    if(!live_resize(game,(unsigned)pixel_width,(unsigned)pixel_height))return false;
    kb_settings_default(&game->settings);
    game->settings_store_ready=kb_settings_store_open(&game->settings_store,NULL)==KILIXSTATE_OK;
    if(game->settings_store_ready){result=kilixstate_load(&game->settings_store,bytes,sizeof(bytes),&loaded);
        if(result==KILIXSTATE_OK){if(!kb_settings_decode(bytes,loaded,&game->settings))persistence_failed(game,&game->settings_save_blocked,KB_NOTICE_SAVE_INCOMPATIBLE);}
        else if(result!=KILIXSTATE_NOT_FOUND)persistence_failed(game,&game->settings_save_blocked,KB_NOTICE_SAVE_FAILED);}
    else persistence_failed(game,&game->settings_save_blocked,KB_NOTICE_SAVE_FAILED);
    kb_camera_set_reduced_motion(&game->camera,game->settings.reduced_motion);
    game->show_controls=true;game->called_pocket=0;
    if(!kb_game_begin_profile(&game->world,&game->match,UINT64_C(1337),&game->content.physics)){
        kb_renderer_destroy(game->renderer);free(game->depth);free(game->color);
        game->renderer=NULL;game->depth=NULL;game->color=NULL;return false;
    }
    game->match_store_ready=kb_match_store_open(&game->match_store,NULL)==KILIXSTATE_OK;
    if(!game->practice&&game->match_store_ready){result=kilixstate_load(&game->match_store,bytes,sizeof(bytes),&loaded);
        if(result==KILIXSTATE_OK){if(!kb_match_save_decode_content(bytes,loaded,&game->content,&game->match,&game->world))persistence_failed(game,&game->save_blocked,KB_NOTICE_SAVE_INCOMPATIBLE);}
        else if(result!=KILIXSTATE_NOT_FOUND)persistence_failed(game,&game->save_blocked,KB_NOTICE_SAVE_FAILED);}
    else if(!game->practice&&!game->match_store_ready)persistence_failed(game,&game->save_blocked,KB_NOTICE_SAVE_FAILED);
    kilix_game_audio_options_init(&audio_options);audio_options.mixer.output_channels=2u;audio_options.cue_count=KB_AUDIO_CUE_COUNT;
    if(kb_data_root(data_root,sizeof(data_root)))audio_options.data.local_root=data_root;
    audio_options.data.environment_variable="KILIX_BILLIARDS_DATA_DIR";audio_options.cues=kb_audio_runtime_cues;
    audio_options.cue_spec_count=kb_audio_runtime_cue_count;audio_options.scenes=kb_audio_runtime_scenes;
    audio_options.scene_count=kb_audio_runtime_scene_count;audio_options.require_mixer=false;
    game->audio_ready=kilix_game_audio_init(&game->audio,&audio_options,audio_error,sizeof(audio_error));
    if(!game->audio_ready){fprintf(stderr,"audio unavailable: %s\n",audio_error[0]?audio_error:"initialization failed");(void)kb_notice_post(&game->notice,KB_NOTICE_AUDIO_UNAVAILABLE,8000,false);}
    kb_audio_frame_reset(&game->audio_frame);apply_settings(game);
    game->audio_diagnostics=kb_audio_runtime_get_diagnostics();
    kb_audio_runtime_start_beds(&game->audio,game->audio_ready);
    check_audio_diagnostics(game);
    if(game->match.phase==KB_PHASE_BALL_IN_HAND)begin_ball_in_hand(game);
    return true;
}

static void fire(kb_live_game *game) {
    kb_shot_command_v1 command;bool is_break=game->match.shot_number==0;
    if(game->shot_active||!kb_shot_from_ui(game->aim,game->power,
       game->spin_x,game->spin_y,game->elevation,12000,&command)) return;
    if(kb_game_apply_called_shot(&game->world,&game->match,&command,game->called_pocket)){
        game->shot_active=true;if(!game->overhead)kb_camera_set_mode(&game->camera,KB_CAMERA_MOTION);
        kb_audio_runtime_add_strike(&game->audio_frame,&game->world,is_break);flush_audio(game);}
}

static void track_motion_camera(kb_live_game *game,double dt) {
    double target[3]={0,0,0};unsigned count=0;
    for(unsigned i=0;i<KB_BALL_COUNT;++i){const kb_ball*b=&game->world.balls[i];
        if(b->active&&!b->pocketed&&(fabs(b->linear_velocity.x)+fabs(b->linear_velocity.y)+fabs(b->linear_velocity.z)>.001)){
            target[0]+=b->position.x;target[1]+=b->position.y;target[2]+=b->position.z;++count;}}
    if(count){target[0]/=count;target[1]/=count;target[2]/=count;kb_camera_track_action(&game->camera,target,dt);}
}

static void move_cue(kb_live_game *game,double dx,double dy) {
    kb_vec3 next=game->cue_candidate;next.x+=dx;next.y+=dy;
    if(cue_position_valid(game,next)){game->cue_candidate=next;kb_physics_ball_set(&game->world,0,next);}
}

static void live_event(kilix_game_host *host,void *user,const kittyin_event *event) {
    kb_live_game *game=user; const kittykb_event *key;kb_ui_command ui_command;
    if(event->kind==KITTYIN_EVENT_FOCUS&&!event->data.focus.focused){kittyin_action_event released[KB_INPUT_EVENT_CAPACITY];(void)kb_input_adapter_release_all(&game->input,released,KB_INPUT_EVENT_CAPACITY);kb_controller_focus_lost(&game->controller,&game->match);kb_pointer_focus_lost(&game->pointer);return;}
    if(event->kind==KITTYIN_EVENT_MOUSE){const kittyin_mouse_event*m=&event->data.mouse;double px,py;bool interactive=!game->controller.help&&!game->controller.settings&&!game->shot_active&&!game->placing_cue&&game->match.phase!=KB_PHASE_PAUSED;
        if(!kb_pointer_local_coordinates(m->x,m->y,kittyts_origin_x(kilix_game_host_terminal(host)),kittyts_origin_y(kilix_game_host_terminal(host)),game->width,game->height,&px,&py))return;
        if(!interactive){kb_pointer_focus_lost(&game->pointer);game->pointer.x=px;game->pointer.y=py;game->pointer.visible=true;return;}
        if(m->action!=KITTYIN_MOUSE_RELEASE)(void)kb_pointer_move(&game->pointer,&game->camera,px,py,(double)game->width,(double)game->height,0.0,interactive?&game->world.balls[0]:NULL,interactive?&game->aim:NULL);
        else {game->pointer.x=px;game->pointer.y=py;game->pointer.visible=true;}
        if(m->action==KITTYIN_MOUSE_PRESS||m->action==KITTYIN_MOUSE_RELEASE)(void)kb_pointer_button(&game->pointer,&game->camera,m->button,m->action==KITTYIN_MOUSE_PRESS,(double)game->width,(double)game->height,0.0,interactive?&game->world.balls[0]:NULL,interactive?&game->aim:NULL);
        else if(m->action==KITTYIN_MOUSE_WHEEL)kb_pointer_wheel(&game->pointer,&game->camera,m->wheel_y);
        return;}
    if(event->kind!=KITTYIN_EVENT_KEY)return;
    key=&event->data.key;
    if(key->action==KITTYKB_ACTION_RELEASE){
        if(key->key=='f'||key->key=='F')kb_controller_set_aim_fine(&game->controller,false);
        if(key->key==' '&&kb_controller_space(&game->controller,&game->match,false)==KB_CONTROLLER_FIRE)fire(game);
        return;
    }
    if(key->action!=KITTYKB_ACTION_PRESS&&key->action!=KITTYKB_ACTION_REPEAT)return;
    ui_command=kb_ui_command_from_key(key->key);
    if(ui_command==KB_UI_COMMAND_QUIT){kilix_game_host_request_stop(host);return;}
    if(ui_command==KB_UI_COMMAND_TOGGLE_SETTINGS){bool closing=game->controller.settings;(void)kb_controller_toggle_settings(&game->controller);kb_pointer_focus_lost(&game->pointer);queue_cue(game,kb_audio_runtime_toggle_cue(closing),900);flush_audio(game);return;}
    if(game->controller.settings){bool changed=false;if(key->key==KITTYKB_KEY_UP)changed=kb_controller_settings_input(&game->controller,&game->settings,-1,0,false);else if(key->key==KITTYKB_KEY_DOWN)changed=kb_controller_settings_input(&game->controller,&game->settings,1,0,false);else if(key->key==KITTYKB_KEY_LEFT)changed=kb_controller_settings_input(&game->controller,&game->settings,0,-1,false);else if(key->key==KITTYKB_KEY_RIGHT)changed=kb_controller_settings_input(&game->controller,&game->settings,0,1,false);else if(key->key==KITTYKB_KEY_ENTER)changed=kb_controller_settings_input(&game->controller,&game->settings,0,0,true);if(changed){apply_settings(game);(void)save_settings(game);queue_cue(game,key->key==KITTYKB_KEY_ENTER?KB_AUDIO_CUE_UI_CONFIRM:KB_AUDIO_CUE_UI_MOVE,850);flush_audio(game);}return;}
    if(ui_command==KB_UI_COMMAND_TOGGLE_HELP){bool closing=game->controller.help;(void)kb_controller_toggle_help(&game->controller);kb_pointer_focus_lost(&game->pointer);queue_cue(game,kb_audio_runtime_toggle_cue(closing),900);flush_audio(game);return;}
    if(game->controller.help)return;
    if(ui_command==KB_UI_COMMAND_TOGGLE_PAUSE){
        bool closing=game->match.phase==KB_PHASE_PAUSED;(void)kb_controller_toggle_pause(&game->controller,&game->match);
        kb_pointer_focus_lost(&game->pointer);
        queue_cue(game,kb_audio_runtime_toggle_cue(closing),900);flush_audio(game);
        return;
    }
    if(game->match.phase==KB_PHASE_PAUSED)return;
    if(game->shot_active)return;
    if(game->placing_cue){
        if(key->key==KITTYKB_KEY_LEFT)move_cue(game,-0.025,0);
        else if(key->key==KITTYKB_KEY_RIGHT)move_cue(game,0.025,0);
        else if(key->key==KITTYKB_KEY_UP)move_cue(game,0,0.025);
        else if(key->key==KITTYKB_KEY_DOWN)move_cue(game,0,-0.025);
        else if(key->key==KITTYKB_KEY_ENTER&&cue_position_valid(game,game->cue_candidate)){
            game->placing_cue=false;(void)kb_match_place_cue_ball(&game->match);(void)save_match(game);queue_cue(game,KB_AUDIO_CUE_UI_CONFIRM,900);flush_audio(game);}
        return;
    }
    if(key->key=='f'||key->key=='F')kb_controller_set_aim_fine(&game->controller,true);
    else if(key->key==KITTYKB_KEY_LEFT||key->key=='a'||key->key=='A')game->aim+=kb_controller_aim_delta(&game->controller,true);
    else if(key->key==KITTYKB_KEY_RIGHT||key->key=='d'||key->key=='D')game->aim+=kb_controller_aim_delta(&game->controller,false);
    else if(key->key=='e'||key->key=='E')(void)kb_controller_adjust_elevation(&game->controller,&game->elevation,true);
    else if(key->key=='b'||key->key=='B')(void)kb_controller_adjust_elevation(&game->controller,&game->elevation,false);
    else if(key->key=='c'||key->key=='C')kb_camera_orbit(&game->camera,-0.10,0.0);
    else if(key->key=='v'||key->key=='V')kb_camera_orbit(&game->camera,0.10,0.0);
    else if(key->key=='w'||key->key=='W')kb_camera_orbit(&game->camera,0.0,0.07);
    else if(key->key=='s'||key->key=='S')kb_camera_orbit(&game->camera,0.0,-0.07);
    else if(key->key==KITTYKB_KEY_UP)game->power=fmin(1.0,game->power+0.05);
    else if(key->key==KITTYKB_KEY_DOWN)game->power=fmax(0.05,game->power-0.05);
    else if(key->key=='j'||key->key=='J')game->spin_x=fmax(-0.9,game->spin_x-0.1);
    else if(key->key=='l'||key->key=='L')game->spin_x=fmin(0.9,game->spin_x+0.1);
    else if(key->key=='i'||key->key=='I')game->spin_y=fmin(0.9,game->spin_y+0.1);
    else if(key->key=='k'||key->key=='K')game->spin_y=fmax(-0.9,game->spin_y-0.1);
    else if(key->key==' ')(void)kb_controller_space(&game->controller,&game->match,true);
    else if(key->key==KITTYKB_KEY_ENTER&&kb_controller_enter(&game->controller,&game->match)==KB_CONTROLLER_FIRE)fire(game);
    else if(key->key==KITTYKB_KEY_TAB||key->key=='o'||key->key=='O'){
        game->overhead=!game->overhead;kb_camera_set_mode(&game->camera,
            game->overhead?KB_CAMERA_OVERHEAD:KB_CAMERA_AIM);}
    else if(key->key=='[')game->called_pocket=(uint8_t)((game->called_pocket+5u)%6u);
    else if(key->key==']')game->called_pocket=(uint8_t)((game->called_pocket+1u)%6u);
    else if(key->key=='q'||key->key=='Q')return;
    else if(key->key=='g'||key->key=='G'){game->settings.show_aim_guide=!game->settings.show_aim_guide;(void)save_settings(game);}
    else if(key->key=='x'||key->key=='X'){game->settings.reduced_motion=!game->settings.reduced_motion;
        kb_camera_set_reduced_motion(&game->camera,game->settings.reduced_motion);(void)save_settings(game);}
    else if(game->practice&&(key->key=='r'||key->key=='R'))
        (void)kb_game_begin_profile(&game->world,&game->match,game->match.rack_seed+1u,&game->content.physics);
    else if(game->match.phase==KB_PHASE_GAME_OVER&&(key->key=='r'||key->key=='R')){
        (void)kb_game_begin_profile(&game->world,&game->match,game->match.rack_seed+1u,&game->content.physics);game->placing_cue=false;(void)save_match(game);}
}

static bool live_step(kilix_game_host *host,void *user,double step_seconds) {
    kb_live_game *game=user; kittyin_action_event actions[KB_INPUT_EVENT_CAPACITY];size_t count,i;
    struct timespec monotonic={0};int64_t now_ms=0;
    if(clock_gettime(CLOCK_MONOTONIC,&monotonic)==0)now_ms=(int64_t)monotonic.tv_sec*1000+monotonic.tv_nsec/1000000;
    count=kb_input_adapter_poll(&game->input,now_ms,actions,KB_INPUT_EVENT_CAPACITY);
    {double value=step_seconds*1000.0;uint32_t elapsed=value>(double)UINT32_MAX?UINT32_MAX:(uint32_t)(value+.5);
     count+=kb_input_adapter_advance(&game->input,elapsed,actions+count,KB_INPUT_EVENT_CAPACITY-count);}
    for(i=0;i<count;++i){kittyin_event synthetic={0};uint32_t key=kb_input_action_key((kb_action)actions[i].action);if(!key)continue;
        synthetic.kind=KITTYIN_EVENT_KEY;synthetic.data.key.key=key;
        synthetic.data.key.action=actions[i].phase==KITTYIN_ACTION_RELEASE?KITTYKB_ACTION_RELEASE:
            actions[i].phase==KITTYIN_ACTION_REPEAT?KITTYKB_ACTION_REPEAT:KITTYKB_ACTION_PRESS;
        live_event(host,user,&synthetic);}
    {double ms=step_seconds*1000.0;uint32_t elapsed=ms>=(double)UINT32_MAX?UINT32_MAX:(uint32_t)(ms+.5);kb_notice_tick(&game->notice,elapsed);}
    if(game->match.phase==KB_PHASE_PAUSED||game->controller.help||game->controller.settings)return true;
    if(game->audio_ready)kilix_game_audio_update(&game->audio,(float)step_seconds);
    kb_controller_step(&game->controller,&game->match,0.004,&game->power);
    if(!game->shot_active)return true;
    if(!kb_physics_step(&game->world))return false;
    if(!game->overhead)track_motion_camera(game,step_seconds);
    kb_audio_runtime_add_world_events(&game->audio_frame,&game->world);flush_audio(game);
    if(!kb_game_forward_events(&game->world,&game->match))return false;
    if(kb_physics_all_sleeping(&game->world)){
        uint8_t previous_player=game->match.current_player;
        if(!kb_match_finish_shot(&game->match))return false;
        game->shot_active=false; game->power=0.25;
        if(game->match.last_resolution.foul!=KB_FOUL_NONE)queue_cue(game,game->match.last_resolution.foul==KB_FOUL_SCRATCH?KB_AUDIO_CUE_SCRATCH:KB_AUDIO_CUE_FOUL,1000);
        if(game->match.phase==KB_PHASE_GAME_OVER)queue_cue(game,game->match.last_resolution.winner==0?KB_AUDIO_CUE_WIN:KB_AUDIO_CUE_LOSS,1000);
        else if(game->match.current_player!=previous_player)queue_cue(game,KB_AUDIO_CUE_TURN,900);
        flush_audio(game);
        if(game->practice){game->match.current_player=0;game->match.phase=KB_PHASE_AIM;}
        if(game->match.phase==KB_PHASE_BALL_IN_HAND)begin_ball_in_hand(game);
        else (void)save_match(game);
        if(!game->overhead){double target[3]={game->world.balls[0].position.x,game->world.balls[0].position.y,game->world.balls[0].position.z};
            kb_camera_set_mode(&game->camera,KB_CAMERA_AIM);kb_camera_set_target(&game->camera,target);}
    }
    return true;
}

static bool live_render(kilix_game_host *host,void *user,double alpha) {
    kb_live_game *game=user; kb_render_state state;kb_ui_hud_model hud_model;int resized_width=0,resized_height=0;(void)alpha;
    if(kittyts_check_resize(kilix_game_host_terminal(host),&resized_width,&resized_height)){
       if(resized_width<64)resized_width=64;
       if(resized_height<64)resized_height=64;
       if(!live_resize(game,(unsigned)resized_width,(unsigned)resized_height))return false;
    }
    (void)snprintf(game->status,sizeof(game->status),"%s  CALLED POCKET %u%s",
        game->practice?"PRACTICE":"LOCAL 8-BALL",game->called_pocket+1u,
        game->placing_cue?"  BALL IN HAND":"");
    if(!kb_ui_hud_from_match(&hud_model,&game->match,game->practice,game->power,game->spin_x,game->spin_y,game->elevation,
       game->called_pocket,game->placing_cue,game->match.phase==KB_PHASE_PAUSED))return false;
    kb_ui_hud_set_notice(&hud_model,&game->notice);
    state=(kb_render_state){.match=&game->match,.hud=&hud_model,.aim_turns=game->aim,
        .power=game->power,.spin_x=game->spin_x,.spin_y=game->spin_y,.elevation=game->elevation,
        .camera=game->overhead?KB_RENDER_CAMERA_OVERHEAD:KB_RENDER_CAMERA_AIM,
        .camera_view=&game->camera,
        .charging=game->controller.charging,.show_controls=game->show_controls,
        .show_aim_guide=game->settings.show_aim_guide,
        .called_pocket=game->called_pocket,.placing_cue=game->placing_cue,
        .paused=game->match.phase==KB_PHASE_PAUSED,.help=game->controller.help,.settings=&game->settings,
        .settings_open=game->controller.settings,.setting_row=game->controller.setting_row,.status=game->status,.notice=&game->notice};
    state.pointer_visible=game->pointer.visible;state.pointer_x=game->pointer.x/(double)game->width;state.pointer_y=game->pointer.y/(double)game->height;
    state.pointer_aim_active=game->pointer.left_down;state.pointer_aim_x=game->pointer.left_origin_x/(double)game->width;state.pointer_aim_y=game->pointer.left_origin_y/(double)game->height;
    state.pointer_camera_drag=game->pointer.right_down;state.pointer_drag_origin_x=game->pointer.right_origin_x/(double)game->width;state.pointer_drag_origin_y=game->pointer.right_origin_y/(double)game->height;
    if(!kb_renderer_draw(game->renderer,&game->world,&state,game->color,game->depth,
                         game->width,game->height))return false;
    return kittyts_present(kilix_game_host_terminal(host),(const uint8_t *)game->color,
                           (int)game->width,(int)game->height);
}

static void live_stop(kilix_game_host *host,void *user) {
    kb_live_game *game=user; (void)host;(void)save_match(game);(void)save_settings(game);
    kb_input_adapter_close(&game->input);
    if(game->audio_ready)kilix_game_audio_shutdown(&game->audio);
    if(game->match_store_ready)kilixstate_store_close(&game->match_store);
    if(game->settings_store_ready)kilixstate_store_close(&game->settings_store);
    kb_renderer_destroy(game->renderer);
    free(game->depth);free(game->color);game->renderer=NULL;
    game->depth=NULL;game->color=NULL;
}

static bool content_valid(const kb_runtime_content*c)
{return c&&kb_physics_profile_valid(&c->physics)&&kb_rules_manifest_v1_matches_canonical(&c->rules_manifest)&&kb_table_manifest_v1_matches_canonical(&c->table_manifest)&&
 c->physics_id==kb_physics_profile_hash(&c->physics)&&c->rules_id==kb_rules_manifest_v1_identity(&c->rules_manifest)&&
 c->table_id==kb_table_manifest_v1_identity(&c->table_manifest)&&c->compatibility_id==kb_content_compatibility_id(c->physics_id,c->rules_id,c->table_id);}
static kb_runtime_content content_from_profile(const kb_physics_profile*p)
{kb_runtime_content c={0};if(p)c.physics=*p;c.rules_manifest=kb_rules_manifest_v1_canonical();c.table_manifest=kb_table_manifest_v1_canonical();
 c.physics_id=kb_physics_profile_hash(&c.physics);c.rules_id=kb_rules_manifest_v1_identity(&c.rules_manifest);c.table_id=kb_table_manifest_v1_identity(&c.table_manifest);
 c.compatibility_id=kb_content_compatibility_id(c.physics_id,c.rules_id,c.table_id);return c;}
int kb_terminal_run_content_notice(bool practice,const kb_runtime_content *content,
                                   kb_notice_code initial_notice) {
    kb_live_game game={0}; kilix_game_host host; kilix_game_host_options options;
    kilix_game_host_callbacks callbacks={live_start,live_event,live_step,live_render,live_stop};
    if(!content_valid(content)||initial_notice>KB_NOTICE_RUNTIME_FATAL)return 2;
    game.practice=practice;game.content=*content;
    if(initial_notice!=KB_NOTICE_NONE)
        (void)kb_notice_post(&game.notice,initial_notice,8000,false);
    kilix_game_host_options_init(&options);
    options.clock.step_ns=INT64_C(1000000000)/KB_PHYSICS_HZ;
    options.clock.max_steps_per_frame=16; options.terminal.framebuffer.min_width=64;
    options.terminal.framebuffer.min_height=64; options.terminal.framebuffer.max_width=4096;
    options.terminal.framebuffer.max_height=2160;
    options.terminal.mouse_tracking=KITTYIN_MOUSE_TRACKING_MOTION;options.terminal.pixel_mouse=true;
    return kilix_game_host_run(&host,&options,&callbacks,&game);
}

int kb_terminal_run_content(bool practice,const kb_runtime_content *content)
{return kb_terminal_run_content_notice(practice,content,KB_NOTICE_NONE);}

int kb_terminal_run_profile(bool practice,const kb_physics_profile *profile)
{kb_runtime_content content=content_from_profile(profile);return kb_terminal_run_content(practice,&content);}

int kb_terminal_run(bool practice)
{kb_physics_profile profile=kb_physics_default_profile();return kb_terminal_run_profile(practice,&profile);}
