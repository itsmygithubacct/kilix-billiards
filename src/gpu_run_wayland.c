#include "kb_gpu.h"
#include "kb_gpu_platform.h"
#include "kb_gpu_scene.h"
#include "kb_game.h"
#include "kb_audio.h"
#include "kb_audio_runtime.h"
#include "kb_camera.h"
#include "kb_controller.h"
#include "kb_paths.h"
#include "kb_persist.h"
#include "kb_profile.h"
#include "kb_pointer.h"
#include "kb_ui.h"
#include "kb_input_adapter.h"
#include "kilix_game_audio.h"
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint64_t now_ns(void){struct timespec t;if(clock_gettime(CLOCK_MONOTONIC,&t)!=0)return 0;return(uint64_t)t.tv_sec*UINT64_C(1000000000)+(uint64_t)t.tv_nsec;}
static kb_ui_command gpu_ui_command(kb_gpu_key key)
{if(key==KB_GPU_KEY_ESCAPE)return kb_ui_command_from_key(27);if(key==KB_GPU_KEY_P)return kb_ui_command_from_key('P');
 if(key==KB_GPU_KEY_H)return kb_ui_command_from_key('H');
 if(key==KB_GPU_KEY_Z)return kb_ui_command_from_key('Z');
 if(key==KB_GPU_KEY_Q)return kb_ui_command_from_key('Q');
 return KB_UI_COMMAND_NONE;}
static kb_gpu_key gpu_action_key(kb_action action)
{switch(action){case KB_ACTION_AIM_LEFT:return KB_GPU_KEY_LEFT;case KB_ACTION_AIM_RIGHT:return KB_GPU_KEY_RIGHT;case KB_ACTION_AIM_FINE:return KB_GPU_KEY_F;case KB_ACTION_POWER:return KB_GPU_KEY_SPACE;case KB_ACTION_POWER_UP:return KB_GPU_KEY_UP;case KB_ACTION_POWER_DOWN:return KB_GPU_KEY_DOWN;case KB_ACTION_SPIN_MODE:case KB_ACTION_SPIN_LEFT:return KB_GPU_KEY_J;case KB_ACTION_SPIN_RIGHT:return KB_GPU_KEY_L;case KB_ACTION_SPIN_UP:return KB_GPU_KEY_I;case KB_ACTION_SPIN_DOWN:return KB_GPU_KEY_K;case KB_ACTION_ELEVATION_UP:return KB_GPU_KEY_E;case KB_ACTION_ELEVATION_DOWN:return KB_GPU_KEY_B;case KB_ACTION_CAMERA_LEFT:return KB_GPU_KEY_C;case KB_ACTION_CAMERA_RIGHT:return KB_GPU_KEY_V;case KB_ACTION_CAMERA_UP:return KB_GPU_KEY_W;case KB_ACTION_CAMERA_DOWN:return KB_GPU_KEY_S;case KB_ACTION_OVERHEAD:return KB_GPU_KEY_TAB;case KB_ACTION_CONFIRM:return KB_GPU_KEY_ENTER;case KB_ACTION_CANCEL:case KB_ACTION_HELP:return KB_GPU_KEY_H;case KB_ACTION_POCKET_PREVIOUS:return KB_GPU_KEY_LEFT_BRACKET;case KB_ACTION_POCKET_NEXT:return KB_GPU_KEY_RIGHT_BRACKET;case KB_ACTION_PAUSE:return KB_GPU_KEY_P;case KB_ACTION_SETTINGS:return KB_GPU_KEY_Z;case KB_ACTION_AIM_GUIDE:return KB_GPU_KEY_G;case KB_ACTION_REDUCED_MOTION:return KB_GPU_KEY_X;case KB_ACTION_RERACK:return KB_GPU_KEY_R;case KB_ACTION_QUIT:return KB_GPU_KEY_ESCAPE;case KB_ACTION_COUNT:break;}return KB_GPU_KEY_NONE;}

static bool cue_valid(const kb_physics_world*w,kb_vec3 p){double xy[KB_BALL_COUNT][2]={{0}};uint16_t mask=0;unsigned i;
 for(i=1;i<KB_BALL_COUNT;++i)if(w->balls[i].active&&!w->balls[i].pocketed){xy[i][0]=w->balls[i].position.x;xy[i][1]=w->balls[i].position.y;mask|=(uint16_t)(UINT16_C(1)<<i);}
 return kb_ball_in_hand_position_valid(p.x,p.y,w->profile.ball_radius,w->profile.table_half_width,w->profile.table_half_length,xy,mask);}
static void gpu_track_camera(kb_camera*c,const kb_physics_world*w,double dt){double target[3]={0,0,0};unsigned count=0,i;
 for(i=0;i<KB_BALL_COUNT;++i){const kb_ball*b=&w->balls[i];if(b->active&&!b->pocketed&&(fabs(b->linear_velocity.x)+fabs(b->linear_velocity.y)+fabs(b->linear_velocity.z)>.001)){target[0]+=b->position.x;target[1]+=b->position.y;target[2]+=b->position.z;++count;}}
 if(count){target[0]/=count;target[1]/=count;target[2]/=count;kb_camera_track_action(c,target,dt);}}
static void gpu_audio_settings(kilix_game_audio*a,bool ready,const kb_settings*s){if(ready){float effects=(float)s->effects_volume/100.0f;kilix_game_audio_set_bus(a,KILIX_GAME_AUDIO_BUS_MASTER,s->muted?0.0f:(float)s->master_volume/100.0f);kilix_game_audio_set_bus(a,KILIX_GAME_AUDIO_BUS_SFX,effects);kilix_game_audio_set_bus(a,KILIX_GAME_AUDIO_BUS_UI,effects);kilix_game_audio_set_bus(a,KILIX_GAME_AUDIO_BUS_AMBIENCE,effects*.45f);kilix_game_audio_set_bus(a,KILIX_GAME_AUDIO_BUS_MUSIC,effects*.35f);}}
static void gpu_queue(kb_audio_frame*f,kb_audio_cue cue,uint16_t gain){(void)kb_audio_frame_add_cue(f,cue,gain,0);}
typedef struct gpu_notice_runtime {kb_notice notice;kb_audio_runtime_diagnostics audio;bool audio_reported;} gpu_notice_runtime;
static void gpu_persistence_failed(gpu_notice_runtime*n,bool*blocked,kb_notice_code code)
{*blocked=true;(void)kb_notice_post(&n->notice,code,0,true);}
static bool gpu_save_settings(kilixstate_store*store,bool ready,const kb_settings*settings,gpu_notice_runtime*n,bool*blocked)
{uint8_t bytes[KB_SETTINGS_ENCODED_SIZE];size_t size=0;bool ok;if(*blocked)return false;ok=ready&&kb_settings_encode(settings,bytes,sizeof bytes,&size)&&kilixstate_save(store,bytes,size)==KILIXSTATE_OK;if(!ok)gpu_persistence_failed(n,blocked,KB_NOTICE_SAVE_FAILED);return ok;}
static bool gpu_save_match(kilixstate_store*store,bool ready,bool practice,const kb_match*m,const kb_physics_world*w,const kb_runtime_content*c,gpu_notice_runtime*n,bool*blocked)
{uint8_t bytes[KB_MATCH_SAVE_MAX_SIZE];size_t size=0;bool ok;if(*blocked||practice||m->phase==KB_PHASE_SHOT_IN_MOTION||m->phase==KB_PHASE_RESOLVE_SHOT)return false;ok=ready&&kb_match_save_encode_content(m,w,c,bytes,sizeof bytes,&size)&&kilixstate_save(store,bytes,size)==KILIXSTATE_OK;if(!ok)gpu_persistence_failed(n,blocked,KB_NOTICE_SAVE_FAILED);return ok;}
static void gpu_check_audio(gpu_notice_runtime*n,bool ready)
{kb_audio_runtime_diagnostics next=kb_audio_runtime_get_diagnostics();if(ready&&!n->audio_reported&&kb_notice_audio_diagnostics_changed(n->audio.overflow,n->audio.playback_failed,n->audio.loop_failed,next.overflow,next.playback_failed,next.loop_failed)){(void)kb_notice_post(&n->notice,KB_NOTICE_AUDIO_DEGRADED,8000,false);n->audio_reported=true;}n->audio=next;}
static void gpu_flush(kilix_game_audio*a,bool ready,kb_audio_frame*f,gpu_notice_runtime*n)
{kb_audio_runtime_flush(a,ready,f);gpu_check_audio(n,ready);}
static void gpu_log_failure(const char*where,kb_gpu_failure f)
{fprintf(stderr,"GPU %s failed: stage=%d code=%d %s\n",where,(int)f.stage,(int)f.technical_code,f.message[0]?f.message:"no technical detail");}

static bool content_valid(const kb_runtime_content*c)
{return c&&kb_physics_profile_valid(&c->physics)&&kb_rules_manifest_v1_matches_canonical(&c->rules_manifest)&&kb_table_manifest_v1_matches_canonical(&c->table_manifest)&&c->physics_id==kb_physics_profile_hash(&c->physics)&&c->rules_id==kb_rules_manifest_v1_identity(&c->rules_manifest)&&c->table_id==kb_table_manifest_v1_identity(&c->table_manifest)&&c->compatibility_id==kb_content_compatibility_id(c->physics_id,c->rules_id,c->table_id);}
static kb_runtime_content content_from_profile(const kb_physics_profile*p)
{kb_runtime_content c={0};if(p)c.physics=*p;c.rules_manifest=kb_rules_manifest_v1_canonical();c.table_manifest=kb_table_manifest_v1_canonical();c.physics_id=kb_physics_profile_hash(&c.physics);c.rules_id=kb_rules_manifest_v1_identity(&c.rules_manifest);c.table_id=kb_table_manifest_v1_identity(&c.table_manifest);c.compatibility_id=kb_content_compatibility_id(c.physics_id,c.rules_id,c.table_id);return c;}
int kb_gpu_run_content(bool practice,const kb_runtime_content *content)
{kb_gpu_window*window=NULL;kb_gpu_scene scene={0};kb_physics_world world={0};kb_match match={0};char error[128];kb_gpu_failure failure={0};
 const kb_physics_profile *profile=content?&content->physics:NULL;
 double aim=.25,power=.25,spin_x=0,spin_y=0,elevation=0;bool shot=false,overhead=false,placing=false,show_guide=true;
 kb_controller controller;
 kb_input_adapter input={0};
 kb_pointer pointer;
 kb_camera camera;
 uint8_t called=0,save_bytes[KB_MATCH_SAVE_MAX_SIZE];kb_vec3 candidate={0};uint64_t previous,input_previous,accum=0;int status=1;
 kb_gpu_frame_pacer pacer;bool dirty=true,first_frame=true,was_renderable;
 kb_settings settings;kilixstate_store settings_store={0},match_store={0};bool settings_store_ready=false,match_store_ready=false,settings_save_blocked=false,save_blocked=false;
 kilix_game_audio audio={0};kb_audio_frame audio_frame;bool audio_ready=false;size_t loaded=0;char data_root[4096]={0};
 gpu_notice_runtime notices={0};uint64_t notice_ns=0,trace_frame=0;
 const char *trace_env=getenv("KILIX_GPU_FRAME_TRACE");
 bool trace_frames=trace_env&&*trace_env&&strcmp(trace_env,"0")!=0;
 if(!content_valid(content))return 2;
 if(!kb_gpu_window_create_diagnostic(960,600,"Kilix Billiards",&window,error,sizeof error,&failure)){gpu_log_failure("backend create",failure);return 2;}
 if(!kb_gpu_scene_init(&scene,kb_gpu_window_width(window),kb_gpu_window_height(window),false)){gpu_log_failure("scene init",kb_gpu_scene_get_failure(&scene));goto done;}
 if(!kb_game_begin_profile(&world,&match,UINT64_C(1337),profile)){(void)kb_notice_post(&notices.notice,KB_NOTICE_RUNTIME_FATAL,0,true);fputs("GPU game initialization failed\n",stderr);goto done;}
 kb_controller_init(&controller);
 kb_input_adapter_init(&input);
 kb_pointer_init(&pointer);
 kb_pointer_set_table_bounds(&pointer,profile->table_half_width,profile->table_half_length);
 kb_camera_init(&camera);camera.target[0]=0;camera.target[1]=0;camera.target[2]=0;
 camera.distance=3.18;camera.yaw=2.225;camera.pitch=.546;kb_camera_update(&camera,0);
 kb_gpu_scene_set_camera(&scene,&camera);
 kb_settings_default(&settings);settings_store_ready=kb_settings_store_open(&settings_store,NULL)==KILIXSTATE_OK;
 if(settings_store_ready){kilixstate_result load=kilixstate_load(&settings_store,save_bytes,sizeof save_bytes,&loaded);if(load==KILIXSTATE_OK){if(!kb_settings_decode(save_bytes,loaded,&settings))gpu_persistence_failed(&notices,&settings_save_blocked,KB_NOTICE_SAVE_INCOMPATIBLE);}else if(load!=KILIXSTATE_NOT_FOUND)gpu_persistence_failed(&notices,&settings_save_blocked,KB_NOTICE_SAVE_FAILED);}else gpu_persistence_failed(&notices,&settings_save_blocked,KB_NOTICE_SAVE_FAILED);
 show_guide=settings.show_aim_guide;
 kb_camera_set_reduced_motion(&camera,settings.reduced_motion);
 match_store_ready=kb_match_store_open(&match_store,NULL)==KILIXSTATE_OK;
 if(!practice&&match_store_ready){kilixstate_result load=kilixstate_load(&match_store,save_bytes,sizeof save_bytes,&loaded);
  if(load==KILIXSTATE_OK){if(!kb_match_save_decode_content(save_bytes,loaded,content,&match,&world))gpu_persistence_failed(&notices,&save_blocked,KB_NOTICE_SAVE_INCOMPATIBLE);}else if(load!=KILIXSTATE_NOT_FOUND)gpu_persistence_failed(&notices,&save_blocked,KB_NOTICE_SAVE_FAILED);}else if(!practice&&!match_store_ready)gpu_persistence_failed(&notices,&save_blocked,KB_NOTICE_SAVE_FAILED);
 {kilix_game_audio_options options;kilix_game_audio_options_init(&options);options.mixer.output_channels=2u;options.cue_count=KB_AUDIO_CUE_COUNT;
  if(kb_data_root(data_root,sizeof data_root))options.data.local_root=data_root;
  options.data.environment_variable="KILIX_BILLIARDS_DATA_DIR";
  options.cues=kb_audio_runtime_cues;options.cue_spec_count=kb_audio_runtime_cue_count;
  options.scenes=kb_audio_runtime_scenes;options.scene_count=kb_audio_runtime_scene_count;options.require_mixer=false;
  audio_ready=kilix_game_audio_init(&audio,&options,error,sizeof error);}
 if(!audio_ready){fprintf(stderr,"audio unavailable: %s\n",error[0]?error:"initialization failed");(void)kb_notice_post(&notices.notice,KB_NOTICE_AUDIO_UNAVAILABLE,8000,false);}
 kb_audio_frame_reset(&audio_frame);gpu_audio_settings(&audio,audio_ready,&settings);notices.audio=kb_audio_runtime_get_diagnostics();kb_audio_runtime_start_beds(&audio,audio_ready);gpu_check_audio(&notices,audio_ready);
 previous=now_ns();input_previous=previous;kb_gpu_frame_pacer_init(&pacer,60,previous);was_renderable=kb_gpu_window_renderable(window);
 /* Nested Wayland/PipeWire presentation must keep advancing while visible.
  * If commits stop, the compositor can retain all EGL buffers and the first
  * GL clear after idle blocks until its slow output-repaint fallback. */
 while(!kb_gpu_window_should_close(window)){kb_gpu_event ev;kittyin_action_event input_events[KB_INPUT_EVENT_CAPACITY];size_t input_count,input_at=0;uint64_t dispatch_now=now_ns(),input_elapsed=dispatch_now-input_previous;bool animate=was_renderable;int timeout=(was_renderable&&kb_gpu_window_frame_ready(window)&&(dirty||animate))?kb_gpu_frame_pacer_timeout_ms(&pacer,dispatch_now,100):100;if(!kb_gpu_window_dispatch(window,timeout))goto done;
  input_previous=dispatch_now;input_count=kb_input_adapter_poll(&input,(int64_t)(dispatch_now/UINT64_C(1000000)),input_events,KB_INPUT_EVENT_CAPACITY);
  input_count+=kb_input_adapter_advance(&input,input_elapsed/UINT64_C(1000000)>UINT32_MAX?UINT32_MAX:(uint32_t)(input_elapsed/UINT64_C(1000000)),input_events+input_count,KB_INPUT_EVENT_CAPACITY-input_count);
  while(input_at<input_count||kb_gpu_window_next_event(window,&ev)){kb_ui_command ui_command;
   if(input_at<input_count){kittyin_action_event action=input_events[input_at++];ev=(kb_gpu_event){.kind=KB_GPU_EVENT_KEY,.key=gpu_action_key((kb_action)action.action),.pressed=action.phase!=KITTYIN_ACTION_RELEASE,.repeat=action.phase==KITTYIN_ACTION_REPEAT};}
   dirty=true;
   if(ev.kind==KB_GPU_EVENT_FOCUS){if(!ev.focused){kittyin_action_event released[KB_INPUT_EVENT_CAPACITY];(void)kb_input_adapter_release_all(&input,released,KB_INPUT_EVENT_CAPACITY);kb_controller_focus_lost(&controller,&match);kb_pointer_focus_lost(&pointer);}continue;}
   if(ev.kind==KB_GPU_EVENT_OVERFLOW){kittyin_action_event released[KB_INPUT_EVENT_CAPACITY];(void)kb_input_adapter_release_all(&input,released,KB_INPUT_EVENT_CAPACITY);kb_controller_focus_lost(&controller,&match);kb_pointer_focus_lost(&pointer);continue;}
   if(ev.kind==KB_GPU_EVENT_POINTER_LEAVE){pointer.visible=false;kb_pointer_focus_lost(&pointer);continue;}
   if(ev.kind==KB_GPU_EVENT_POINTER_ENTER||ev.kind==KB_GPU_EVENT_POINTER_MOTION||ev.kind==KB_GPU_EVENT_POINTER_BUTTON||ev.kind==KB_GPU_EVENT_POINTER_AXIS){bool interactive=!controller.help&&!controller.settings&&!shot&&!placing&&match.phase!=KB_PHASE_PAUSED;double width=(double)kb_gpu_window_width(window),height=(double)kb_gpu_window_height(window);if(ev.kind!=KB_GPU_EVENT_POINTER_AXIS){pointer.x=ev.surface_x;pointer.y=ev.surface_y;pointer.visible=true;}if(!interactive){kb_pointer_focus_lost(&pointer);continue;}if(ev.kind==KB_GPU_EVENT_POINTER_MOTION||ev.kind==KB_GPU_EVENT_POINTER_ENTER)(void)kb_pointer_move(&pointer,&camera,ev.surface_x,ev.surface_y,width,height,0,&world.balls[0],&aim);else if(ev.kind==KB_GPU_EVENT_POINTER_BUTTON){unsigned button=ev.button==KB_GPU_POINTER_BUTTON_LEFT?1u:ev.button==KB_GPU_POINTER_BUTTON_RIGHT?3u:0u;if(button)(void)kb_pointer_button(&pointer,&camera,button,ev.pressed,width,height,0,&world.balls[0],&aim);}else if(ev.kind==KB_GPU_EVENT_POINTER_AXIS){int wheel=ev.axis_y120?(ev.axis_y120/120):(ev.axis_y>0?1:ev.axis_y<0?-1:0);kb_pointer_wheel(&pointer,&camera,wheel);}continue;}
   if(ev.kind!=KB_GPU_EVENT_KEY)continue;
   if(!ev.pressed){if(ev.key==KB_GPU_KEY_F)kb_controller_set_aim_fine(&controller,false);if(ev.key==KB_GPU_KEY_SPACE&&kb_controller_space(&controller,&match,false)==KB_CONTROLLER_FIRE){kb_shot_command_v1 cmd;bool is_break=match.shot_number==0;if(kb_shot_from_ui(aim,power,spin_x,spin_y,elevation,12000,&cmd)&&kb_game_apply_called_shot(&world,&match,&cmd,called)){shot=true;if(!overhead)kb_camera_set_mode(&camera,KB_CAMERA_MOTION);kb_audio_runtime_add_strike(&audio_frame,&world,is_break);gpu_flush(&audio,audio_ready,&audio_frame,&notices);}}continue;}
   ui_command=gpu_ui_command(ev.key);
   if(ui_command==KB_UI_COMMAND_QUIT){status=0;goto done;}
   if(ui_command==KB_UI_COMMAND_TOGGLE_SETTINGS){bool closing=controller.settings;(void)kb_controller_toggle_settings(&controller);gpu_queue(&audio_frame,kb_audio_runtime_toggle_cue(closing),900);gpu_flush(&audio,audio_ready,&audio_frame,&notices);continue;}
   if(controller.settings){bool changed=false;if(ev.key==KB_GPU_KEY_UP)changed=kb_controller_settings_input(&controller,&settings,-1,0,false);else if(ev.key==KB_GPU_KEY_DOWN)changed=kb_controller_settings_input(&controller,&settings,1,0,false);else if(ev.key==KB_GPU_KEY_LEFT)changed=kb_controller_settings_input(&controller,&settings,0,-1,false);else if(ev.key==KB_GPU_KEY_RIGHT)changed=kb_controller_settings_input(&controller,&settings,0,1,false);else if(ev.key==KB_GPU_KEY_ENTER)changed=kb_controller_settings_input(&controller,&settings,0,0,true);if(changed){show_guide=settings.show_aim_guide;kb_camera_set_reduced_motion(&camera,settings.reduced_motion);gpu_audio_settings(&audio,audio_ready,&settings);(void)gpu_save_settings(&settings_store,settings_store_ready,&settings,&notices,&settings_save_blocked);gpu_queue(&audio_frame,ev.key==KB_GPU_KEY_ENTER?KB_AUDIO_CUE_UI_CONFIRM:KB_AUDIO_CUE_UI_MOVE,850);gpu_flush(&audio,audio_ready,&audio_frame,&notices);}continue;}
   if(ui_command==KB_UI_COMMAND_TOGGLE_HELP){bool closing=controller.help;(void)kb_controller_toggle_help(&controller);gpu_queue(&audio_frame,kb_audio_runtime_toggle_cue(closing),900);gpu_flush(&audio,audio_ready,&audio_frame,&notices);continue;}
   if(controller.help)continue;
   if(ui_command==KB_UI_COMMAND_TOGGLE_PAUSE){bool closing=match.phase==KB_PHASE_PAUSED;(void)kb_controller_toggle_pause(&controller,&match);gpu_queue(&audio_frame,kb_audio_runtime_toggle_cue(closing),900);gpu_flush(&audio,audio_ready,&audio_frame,&notices);continue;}
   if(match.phase==KB_PHASE_PAUSED)continue;
   if(ev.key==KB_GPU_KEY_Q)continue;
   if(ev.key==KB_GPU_KEY_TAB||ev.key==KB_GPU_KEY_O){overhead=!overhead;
    kb_camera_set_mode(&camera,overhead?KB_CAMERA_OVERHEAD:KB_CAMERA_AIM);}
   if(shot)continue;
   if(placing){kb_vec3 next=candidate;
    if(ev.key==KB_GPU_KEY_LEFT)next.x-=.025;else if(ev.key==KB_GPU_KEY_RIGHT)next.x+=.025;
    else if(ev.key==KB_GPU_KEY_UP)next.y+=.025;else if(ev.key==KB_GPU_KEY_DOWN)next.y-=.025;
    else if(ev.key==KB_GPU_KEY_ENTER&&cue_valid(&world,candidate)){placing=false;(void)kb_match_place_cue_ball(&match);gpu_queue(&audio_frame,KB_AUDIO_CUE_UI_CONFIRM,900);gpu_flush(&audio,audio_ready,&audio_frame,&notices);continue;}
    if(cue_valid(&world,next)){candidate=next;kb_physics_ball_set(&world,0,candidate);}continue;}
   if(ev.key==KB_GPU_KEY_F)kb_controller_set_aim_fine(&controller,true);
   else if(ev.key==KB_GPU_KEY_E)(void)kb_controller_adjust_elevation(&controller,&elevation,true);
   else if(ev.key==KB_GPU_KEY_B)(void)kb_controller_adjust_elevation(&controller,&elevation,false);
   else if(ev.key==KB_GPU_KEY_C)kb_camera_orbit(&camera,-.10,0);
   else if(ev.key==KB_GPU_KEY_V)kb_camera_orbit(&camera,.10,0);
   else if(ev.key==KB_GPU_KEY_W)kb_camera_orbit(&camera,0,.07);
   else if(ev.key==KB_GPU_KEY_S)kb_camera_orbit(&camera,0,-.07);
   else if(ev.key==KB_GPU_KEY_LEFT||ev.key==KB_GPU_KEY_A)aim+=kb_controller_aim_delta(&controller,true);
   else if(ev.key==KB_GPU_KEY_RIGHT||ev.key==KB_GPU_KEY_D)aim+=kb_controller_aim_delta(&controller,false);
   else if(ev.key==KB_GPU_KEY_UP)power=fmin(1,power+.05);
   else if(ev.key==KB_GPU_KEY_DOWN)power=fmax(.05,power-.05);
   else if(ev.key==KB_GPU_KEY_J)spin_x=fmax(-.9,spin_x-.1);else if(ev.key==KB_GPU_KEY_L)spin_x=fmin(.9,spin_x+.1);
   else if(ev.key==KB_GPU_KEY_I)spin_y=fmin(.9,spin_y+.1);else if(ev.key==KB_GPU_KEY_K)spin_y=fmax(-.9,spin_y-.1);
   else if(ev.key==KB_GPU_KEY_LEFT_BRACKET)called=(uint8_t)((called+5u)%6u);
   else if(ev.key==KB_GPU_KEY_RIGHT_BRACKET)called=(uint8_t)((called+1u)%6u);
   else if(ev.key==KB_GPU_KEY_G){show_guide=!show_guide;settings.show_aim_guide=show_guide;(void)gpu_save_settings(&settings_store,settings_store_ready,&settings,&notices,&settings_save_blocked);}
   else if(ev.key==KB_GPU_KEY_X){settings.reduced_motion=!settings.reduced_motion;kb_camera_set_reduced_motion(&camera,settings.reduced_motion);(void)gpu_save_settings(&settings_store,settings_store_ready,&settings,&notices,&settings_save_blocked);}
   else if(ev.key==KB_GPU_KEY_SPACE)(void)kb_controller_space(&controller,&match,true);
   else if(ev.key==KB_GPU_KEY_ENTER&&kb_controller_enter(&controller,&match)==KB_CONTROLLER_FIRE){kb_shot_command_v1 cmd;bool is_break=match.shot_number==0;if(kb_shot_from_ui(aim,power,spin_x,spin_y,elevation,12000,&cmd)&&kb_game_apply_called_shot(&world,&match,&cmd,called)){shot=true;if(!overhead)kb_camera_set_mode(&camera,KB_CAMERA_MOTION);kb_audio_runtime_add_strike(&audio_frame,&world,is_break);gpu_flush(&audio,audio_ready,&audio_frame,&notices);}}
   else if((practice||match.phase==KB_PHASE_GAME_OVER)&&ev.key==KB_GPU_KEY_R){(void)kb_game_begin_profile(&world,&match,match.rack_seed+1u,profile);placing=false;}}
  {uint64_t current=now_ns(),elapsed;bool renderable=kb_gpu_window_renderable(window);if(renderable!=was_renderable){was_renderable=renderable;if(!renderable){kb_controller_focus_lost(&controller,&match);kb_pointer_focus_lost(&pointer);}accum=0;previous=current;kb_gpu_frame_pacer_reset(&pacer,current);dirty=renderable;first_frame=renderable;}elapsed=current-previous;previous=current;if(elapsed>UINT64_C(250000000))elapsed=UINT64_C(250000000);notice_ns+=elapsed;if(notice_ns>=UINT64_C(1000000)){uint64_t ms=notice_ns/UINT64_C(1000000);kb_notice_tick(&notices.notice,ms>UINT32_MAX?UINT32_MAX:(uint32_t)ms);notice_ns%=UINT64_C(1000000);}if(renderable&&audio_ready)kilix_game_audio_update(&audio,(float)((double)elapsed/1000000000.0));if(renderable&&match.phase!=KB_PHASE_PAUSED&&!controller.help&&!controller.settings)accum+=elapsed;}
  {unsigned steps=0;while(accum>=UINT64_C(1000000000)/KB_PHYSICS_HZ&&steps++<16u){kb_controller_step(&controller,&match,.004,&power);if(shot&&!kb_physics_step(&world))goto done;if(shot&&!overhead)gpu_track_camera(&camera,&world,1.0/(double)KB_PHYSICS_HZ);
   if(shot){kb_audio_runtime_add_world_events(&audio_frame,&world);gpu_flush(&audio,audio_ready,&audio_frame,&notices);if(!kb_game_forward_events(&world,&match))goto done;}
   if(shot&&kb_physics_all_sleeping(&world)){uint8_t previous_player=match.current_player;if(!kb_match_finish_shot(&match))goto done;shot=false;power=.25;if(practice){match.current_player=0;match.phase=KB_PHASE_AIM;}
    if(match.last_resolution.foul!=KB_FOUL_NONE)gpu_queue(&audio_frame,match.last_resolution.foul==KB_FOUL_SCRATCH?KB_AUDIO_CUE_SCRATCH:KB_AUDIO_CUE_FOUL,1000);
    if(match.phase==KB_PHASE_GAME_OVER)gpu_queue(&audio_frame,match.last_resolution.winner==0?KB_AUDIO_CUE_WIN:KB_AUDIO_CUE_LOSS,1000);else if(match.current_player!=previous_player)gpu_queue(&audio_frame,KB_AUDIO_CUE_TURN,900);gpu_flush(&audio,audio_ready,&audio_frame,&notices);
    if(match.phase==KB_PHASE_BALL_IN_HAND){candidate=(kb_vec3){0,-.64,world.profile.ball_radius};if(!cue_valid(&world,candidate))candidate=(kb_vec3){0,0,world.profile.ball_radius};kb_physics_ball_set(&world,0,candidate);placing=true;}else (void)gpu_save_match(&match_store,match_store_ready,practice,&match,&world,content,&notices,&save_blocked);
    if(!overhead){double target[3]={world.balls[0].position.x,world.balls[0].position.y,world.balls[0].position.z};kb_camera_set_mode(&camera,KB_CAMERA_AIM);kb_camera_set_target(&camera,target);}}
   accum-=UINT64_C(1000000000)/KB_PHYSICS_HZ;}}
  {uint64_t current=now_ns();bool animate_now=kb_gpu_window_renderable(window);if(kb_gpu_window_renderable(window)&&kb_gpu_window_frame_ready(window)&&(first_frame||((dirty||animate_now)&&kb_gpu_frame_pacer_consume(&pacer,current)))){uint64_t frame_start=now_ns(),request_end,draw_end;kb_ui_hud_model hud;if(first_frame)kb_gpu_frame_pacer_reset(&pacer,current);first_frame=false;if(!kb_gpu_window_request_frame(window))goto done;request_end=now_ns();kb_gpu_scene_set_camera(&scene,&camera);if(!kb_ui_hud_from_match(&hud,&match,practice,power,spin_x,spin_y,elevation,called,placing,match.phase==KB_PHASE_PAUSED))goto done;kb_ui_hud_set_notice(&hud,&notices.notice);if(
    !kb_gpu_scene_draw(&scene,&world,kb_gpu_window_width(window),kb_gpu_window_height(window),aim,overhead,!shot,called,show_guide,&hud,controller.help,&settings,controller.setting_row,controller.settings,&pointer)){(void)kb_notice_post(&notices.notice,KB_NOTICE_RUNTIME_FATAL,0,true);gpu_log_failure("scene draw",kb_gpu_scene_get_failure(&scene));goto done;}draw_end=now_ns();if(!kb_gpu_window_swap_diagnostic(window,&failure)){(void)kb_notice_post(&notices.notice,KB_NOTICE_RUNTIME_FATAL,0,true);gpu_log_failure("swap",failure);goto done;}if(trace_frames){uint64_t frame_end=now_ns();fprintf(stderr,"kilix-billiards: frame-work frame=%" PRIu64 " width=%u height=%u start_ns=%" PRIu64 " end_ns=%" PRIu64 " work_ns=%" PRIu64 " request_ns=%" PRIu64 " draw_ns=%" PRIu64 " swap_ns=%" PRIu64 "\n",++trace_frame,kb_gpu_window_width(window),kb_gpu_window_height(window),frame_start,frame_end,frame_end-frame_start,request_end-frame_start,draw_end-request_end,frame_end-draw_end);}dirty=false;}}}
    status=0;
done:kb_input_adapter_close(&input);(void)gpu_save_settings(&settings_store,settings_store_ready,&settings,&notices,&settings_save_blocked);(void)gpu_save_match(&match_store,match_store_ready,practice,&match,&world,content,&notices,&save_blocked);if(audio_ready)kilix_game_audio_shutdown(&audio);if(settings_store_ready)kilixstate_store_close(&settings_store);if(match_store_ready)kilixstate_store_close(&match_store);kb_gpu_scene_destroy(&scene);kb_gpu_window_destroy(window);return status;}

int kb_gpu_run_profile(bool practice,const kb_physics_profile *profile)
{kb_runtime_content content=content_from_profile(profile);return kb_gpu_run_content(practice,&content);}

int kb_gpu_run(bool practice)
{kb_physics_profile profile=kb_physics_default_profile();return kb_gpu_run_profile(practice,&profile);}
