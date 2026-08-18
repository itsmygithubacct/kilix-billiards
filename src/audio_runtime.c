#include "kb_audio_runtime.h"

#include <math.h>
#include <stdint.h>
#include <stdatomic.h>

#define CUE(id,name,gain) {id,0u,"assets/audio/" name ".wav",gain,1.0f,false}
const kilix_game_audio_cue_spec kb_audio_runtime_cues[]={
 CUE(KB_AUDIO_CUE_BREAK,"break",.85f),CUE(KB_AUDIO_CUE_BALL_CONTACT,"ball-contact",.55f),
 CUE(KB_AUDIO_CUE_CUSHION,"cushion",.48f),CUE(KB_AUDIO_CUE_POCKET,"pocket",.72f),
 CUE(KB_AUDIO_CUE_FOUL,"foul",.70f),CUE(KB_AUDIO_CUE_WIN,"win",.78f),
 CUE(KB_AUDIO_CUE_CUE_SOFT,"cue-soft",.70f),CUE(KB_AUDIO_CUE_CUE_MEDIUM,"cue-medium",.82f),
 CUE(KB_AUDIO_CUE_CUE_HARD,"cue-hard",.92f),CUE(KB_AUDIO_CUE_BALL_CONTACT_SOFT,"ball-contact-soft",.48f),
 CUE(KB_AUDIO_CUE_BALL_CONTACT_MEDIUM,"ball-contact-medium",.58f),CUE(KB_AUDIO_CUE_BALL_CONTACT_HARD,"ball-contact-hard",.68f),
 CUE(KB_AUDIO_CUE_CUSHION_SOFT,"cushion-soft",.42f),CUE(KB_AUDIO_CUE_CUSHION_MEDIUM,"cushion-medium",.52f),
 CUE(KB_AUDIO_CUE_CUSHION_HARD,"cushion-hard",.62f),CUE(KB_AUDIO_CUE_SCRATCH,"scratch",.82f),
 CUE(KB_AUDIO_CUE_TURN,"turn",.55f),CUE(KB_AUDIO_CUE_LOSS,"loss",.78f),
 CUE(KB_AUDIO_CUE_UI_MOVE,"ui-move",.38f),CUE(KB_AUDIO_CUE_UI_CONFIRM,"ui-confirm",.55f),
 CUE(KB_AUDIO_CUE_AMBIENCE,"ambience",.24f),CUE(KB_AUDIO_CUE_MUSIC,"music",.20f),
 CUE(KB_AUDIO_CUE_UI_BACK,"ui-back",.48f),CUE(KB_AUDIO_CUE_TITLE_MUSIC,"title-music",.22f),
 CUE(KB_AUDIO_CUE_MATCH_MUSIC,"match-music",.18f)
};
#undef CUE
const size_t kb_audio_runtime_cue_count=sizeof kb_audio_runtime_cues/sizeof kb_audio_runtime_cues[0];
const kilix_game_music_scene_spec kb_audio_runtime_scenes[]={
 {KB_AUDIO_MUSIC_TITLE,KB_AUDIO_CUE_TITLE_MUSIC,0u,.22f,true},
 {KB_AUDIO_MUSIC_MATCH,KB_AUDIO_CUE_MATCH_MUSIC,0u,.18f,true}
};
const size_t kb_audio_runtime_scene_count=sizeof kb_audio_runtime_scenes/sizeof kb_audio_runtime_scenes[0];

static _Atomic uint64_t diag_submitted,diag_coalesced,diag_dropped,
                        diag_overflow,diag_playback_failed,diag_loop_failed;
static void diag_add(_Atomic uint64_t*counter,uint64_t amount)
{uint64_t old=atomic_load_explicit(counter,memory_order_relaxed);while(amount&&old!=UINT64_MAX){uint64_t next=UINT64_MAX-old<amount?UINT64_MAX:old+amount;if(atomic_compare_exchange_weak_explicit(counter,&old,next,memory_order_relaxed,memory_order_relaxed))break;}}
kb_audio_runtime_diagnostics kb_audio_runtime_get_diagnostics(void)
{return(kb_audio_runtime_diagnostics){atomic_load_explicit(&diag_submitted,memory_order_relaxed),atomic_load_explicit(&diag_coalesced,memory_order_relaxed),atomic_load_explicit(&diag_dropped,memory_order_relaxed),atomic_load_explicit(&diag_overflow,memory_order_relaxed),atomic_load_explicit(&diag_playback_failed,memory_order_relaxed),atomic_load_explicit(&diag_loop_failed,memory_order_relaxed)};}

static uint32_t milli(double value)
{if(!(value>0))return 0;if(value>=(double)UINT32_MAX/1000.0)return UINT32_MAX;return (uint32_t)(value*1000.0+.5);}
static int32_t position_milli(double value)
{if(value>=(double)INT32_MAX/1000.0)return INT32_MAX;if(value<=(double)INT32_MIN/1000.0)return INT32_MIN;return (int32_t)(value*1000.0+(value>=0?.5:-.5));}

void kb_audio_runtime_add_world_events(kb_audio_frame*frame,const kb_physics_world*w)
{if(!frame||!w)return;int32_t half=position_milli(w->profile.table_half_width);for(uint32_t i=0;i<w->event_count;++i){const kb_physics_event*e=&w->events[i];double x=0;if(e->ball_a<KB_MAX_BALLS)x=w->balls[e->ball_a].position.x;if(e->kind==KB_EVENT_BALL_BALL&&e->ball_b<KB_MAX_BALLS)x=(x+w->balls[e->ball_b].position.x)*.5;if(e->kind==KB_EVENT_BALL_BALL)(void)kb_audio_frame_add_impact(frame,KB_AUDIO_IMPACT_BALL,milli(e->impulse),position_milli(x),half);else if(e->kind==KB_EVENT_CUSHION)(void)kb_audio_frame_add_impact(frame,KB_AUDIO_IMPACT_CUSHION,milli(e->impulse),position_milli(x),half);else if(e->kind==KB_EVENT_POCKET)(void)kb_audio_frame_add_cue(frame,e->ball_a==0?KB_AUDIO_CUE_SCRATCH:KB_AUDIO_CUE_POCKET,800u,kb_audio_world_pan(position_milli(x),half));}}

void kb_audio_runtime_add_strike(kb_audio_frame*frame,const kb_physics_world*w,bool is_break)
{if(!frame||!w)return;const kb_ball*b=&w->balls[0];double speed=sqrt(b->linear_velocity.x*b->linear_velocity.x+b->linear_velocity.y*b->linear_velocity.y+b->linear_velocity.z*b->linear_velocity.z);uint32_t impulse=milli(speed*w->profile.ball_mass);if(is_break)(void)kb_audio_frame_add_cue(frame,KB_AUDIO_CUE_BREAK,kb_audio_impulse_gain(impulse),kb_audio_world_pan(position_milli(b->position.x),position_milli(w->profile.table_half_width)));else (void)kb_audio_frame_add_impact(frame,KB_AUDIO_IMPACT_CUE,impulse,position_milli(b->position.x),position_milli(w->profile.table_half_width));}

static kilix_game_audio_bus cue_bus(kb_audio_cue cue)
{if(cue==KB_AUDIO_CUE_UI_MOVE||cue==KB_AUDIO_CUE_UI_CONFIRM||cue==KB_AUDIO_CUE_UI_BACK)return KILIX_GAME_AUDIO_BUS_UI;if(cue==KB_AUDIO_CUE_AMBIENCE)return KILIX_GAME_AUDIO_BUS_AMBIENCE;if(cue==KB_AUDIO_CUE_MUSIC||cue==KB_AUDIO_CUE_TITLE_MUSIC||cue==KB_AUDIO_CUE_MATCH_MUSIC)return KILIX_GAME_AUDIO_BUS_MUSIC;return KILIX_GAME_AUDIO_BUS_SFX;}
void kb_audio_runtime_flush(kilix_game_audio*a,bool ready,kb_audio_frame*frame)
{if(!frame)return;diag_add(&diag_submitted,frame->submitted);diag_add(&diag_coalesced,frame->coalesced);diag_add(&diag_dropped,frame->dropped);if(frame->overflowed)diag_add(&diag_overflow,1u);for(uint8_t i=0;i<frame->count;++i)if(!ready||kilix_game_audio_play_pan(a,(uint32_t)frame->events[i].cue,cue_bus(frame->events[i].cue),(float)frame->events[i].gain_milli/1000.0f,1.0f,(float)frame->events[i].pan_milli/1000.0f)<0)diag_add(&diag_playback_failed,1u);kb_audio_frame_reset(frame);}
void kb_audio_runtime_start_beds(kilix_game_audio*a,bool ready)
{if(!ready){diag_add(&diag_loop_failed,2u);return;}if(kilix_game_audio_loop(a,KB_AUDIO_CUE_AMBIENCE,KILIX_GAME_AUDIO_BUS_AMBIENCE,.32f,1)<0)diag_add(&diag_loop_failed,1u);(void)kb_audio_runtime_set_music(a,true,KB_AUDIO_MUSIC_MATCH);}
bool kb_audio_runtime_set_music(kilix_game_audio*a,bool ready,kb_audio_music_scene scene)
{bool ok=ready&&a&&(scene==KB_AUDIO_MUSIC_TITLE||scene==KB_AUDIO_MUSIC_MATCH)&&kilix_game_audio_set_scene(a,(uint32_t)scene);if(!ok)diag_add(&diag_loop_failed,1u);return ok;}
kb_audio_cue kb_audio_runtime_toggle_cue(bool closing)
{return closing?KB_AUDIO_CUE_UI_BACK:KB_AUDIO_CUE_UI_CONFIRM;}
