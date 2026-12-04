#include "kb_audio_runtime.h"

#include <math.h>
#include <stdint.h>
#include <stdatomic.h>

/* Bank gains balance the peak-normalized cues against each other: impacts sit
 * high, UI below them, beds and music well under the play sounds. */
#define CUE(id,name,gain) {id,0u,"assets/audio/" name ".wav",gain,1.0f,false}
const kilix_game_audio_cue_spec kb_audio_runtime_cues[]={
 CUE(KB_AUDIO_CUE_BREAK,"break",1.00f),CUE(KB_AUDIO_CUE_BALL_CONTACT,"ball-contact",.80f),
 CUE(KB_AUDIO_CUE_CUSHION,"cushion",.85f),CUE(KB_AUDIO_CUE_POCKET,"pocket",.90f),
 CUE(KB_AUDIO_CUE_FOUL,"foul",.60f),CUE(KB_AUDIO_CUE_WIN,"win",.70f),
 CUE(KB_AUDIO_CUE_CUE_SOFT,"cue-soft",.90f),CUE(KB_AUDIO_CUE_CUE_MEDIUM,"cue-medium",.95f),
 CUE(KB_AUDIO_CUE_CUE_HARD,"cue-hard",1.00f),CUE(KB_AUDIO_CUE_BALL_CONTACT_SOFT,"ball-contact-soft",.85f),
 CUE(KB_AUDIO_CUE_BALL_CONTACT_MEDIUM,"ball-contact-medium",.85f),CUE(KB_AUDIO_CUE_BALL_CONTACT_HARD,"ball-contact-hard",.90f),
 CUE(KB_AUDIO_CUE_CUSHION_SOFT,"cushion-soft",.90f),CUE(KB_AUDIO_CUE_CUSHION_MEDIUM,"cushion-medium",.90f),
 CUE(KB_AUDIO_CUE_CUSHION_HARD,"cushion-hard",.95f),CUE(KB_AUDIO_CUE_SCRATCH,"scratch",.80f),
 CUE(KB_AUDIO_CUE_TURN,"turn",.45f),CUE(KB_AUDIO_CUE_LOSS,"loss",.65f),
 CUE(KB_AUDIO_CUE_UI_MOVE,"ui-move",.45f),CUE(KB_AUDIO_CUE_UI_CONFIRM,"ui-confirm",.50f),
 CUE(KB_AUDIO_CUE_AMBIENCE,"ambience",.50f),CUE(KB_AUDIO_CUE_MUSIC,"music",.30f),
 CUE(KB_AUDIO_CUE_UI_BACK,"ui-back",.45f),CUE(KB_AUDIO_CUE_TITLE_MUSIC,"title-music",.45f),
 CUE(KB_AUDIO_CUE_MATCH_MUSIC,"match-music",.30f),CUE(KB_AUDIO_CUE_ROLL,"roll",.30f),
 CUE(KB_AUDIO_CUE_RACK,"rack",.70f),CUE(KB_AUDIO_CUE_APPLAUSE,"applause",.55f),
 CUE(KB_AUDIO_CUE_POWER_TICK,"power-tick",.35f)
};
#undef CUE
const size_t kb_audio_runtime_cue_count=sizeof kb_audio_runtime_cues/sizeof kb_audio_runtime_cues[0];
const kilix_game_music_scene_spec kb_audio_runtime_scenes[]={
 {KB_AUDIO_MUSIC_TITLE,KB_AUDIO_CUE_TITLE_MUSIC,0u,.45f,true},
 {KB_AUDIO_MUSIC_MATCH,KB_AUDIO_CUE_MATCH_MUSIC,0u,.30f,true}
};
const size_t kb_audio_runtime_scene_count=sizeof kb_audio_runtime_scenes/sizeof kb_audio_runtime_scenes[0];

pcmmix_options kb_audio_runtime_mixer_options(void)
{
    pcmmix_options o;
    pcmmix_options_init(&o);
    o.sample_rate = KB_AUDIO_SAMPLE_RATE; /* the bank's WAV rate: no resampling */
    o.output_channels = 2u;
    o.max_voices = 24u;
    o.latency_ms = 30u;
    o.soft_clip = true;
    return o;
}

bool kb_audio_runtime_bank_complete(const kilix_game_audio *audio)
{
    return audio && audio->ready && audio->loaded_variants == kb_audio_runtime_cue_count;
}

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
{if(!frame||!w)return;int32_t half=position_milli(w->profile.table_half_width);for(uint32_t i=0;i<w->event_count;++i){const kb_physics_event*e=&w->events[i];double x=0;if(e->ball_a<KB_MAX_BALLS)x=w->balls[e->ball_a].position.x;if(e->kind==KB_EVENT_BALL_BALL&&e->ball_b<KB_MAX_BALLS)x=(x+w->balls[e->ball_b].position.x)*.5;if(e->kind==KB_EVENT_BALL_BALL)(void)kb_audio_frame_add_impact(frame,KB_AUDIO_IMPACT_BALL,milli(e->impulse),position_milli(x),half);else if(e->kind==KB_EVENT_CUSHION)(void)kb_audio_frame_add_impact(frame,KB_AUDIO_IMPACT_CUSHION,milli(e->impulse),position_milli(x),half);else if(e->kind==KB_EVENT_POCKET)(void)kb_audio_frame_add_cue(frame,e->ball_a==0?KB_AUDIO_CUE_SCRATCH:KB_AUDIO_CUE_POCKET,850u,kb_audio_world_pan(position_milli(x),half));}}

/* The strike's loudness and timbre follow the shot's power: the cue ball's
 * speed against the fastest stroke (4.6 m/s; 8.5 m/s on the break). */
void kb_audio_runtime_add_strike(kb_audio_frame*frame,const kb_physics_world*w,bool is_break)
{
    if(!frame||!w)return;
    const kb_ball*b=&w->balls[0];
    double speed=sqrt(b->linear_velocity.x*b->linear_velocity.x+b->linear_velocity.y*b->linear_velocity.y+b->linear_velocity.z*b->linear_velocity.z);
    int32_t half=position_milli(w->profile.table_half_width);
    int16_t pan=kb_audio_world_pan(position_milli(b->position.x),half);
    if(is_break){double p=speed/8.5;if(p>1)p=1;(void)kb_audio_frame_add_cue(frame,KB_AUDIO_CUE_BREAK,(uint16_t)(450.0+550.0*p+.5),pan);return;}
    double power=speed/4.6;if(power>1)power=1;if(!(power>0))power=0;
    kb_audio_cue cue=power<0.30?KB_AUDIO_CUE_CUE_SOFT:power<0.70?KB_AUDIO_CUE_CUE_MEDIUM:KB_AUDIO_CUE_CUE_HARD;
    (void)kb_audio_frame_add_cue(frame,cue,(uint16_t)(300.0+700.0*sqrt(power)+.5),pan);
}

static kilix_game_audio_bus cue_bus(kb_audio_cue cue)
{if(cue==KB_AUDIO_CUE_UI_MOVE||cue==KB_AUDIO_CUE_UI_CONFIRM||cue==KB_AUDIO_CUE_UI_BACK||cue==KB_AUDIO_CUE_POWER_TICK)return KILIX_GAME_AUDIO_BUS_UI;if(cue==KB_AUDIO_CUE_AMBIENCE||cue==KB_AUDIO_CUE_APPLAUSE)return KILIX_GAME_AUDIO_BUS_AMBIENCE;if(cue==KB_AUDIO_CUE_MUSIC||cue==KB_AUDIO_CUE_TITLE_MUSIC||cue==KB_AUDIO_CUE_MATCH_MUSIC)return KILIX_GAME_AUDIO_BUS_MUSIC;return KILIX_GAME_AUDIO_BUS_SFX;}

/* Small pitch differences keep repeated clicks and thuds from sounding
 * machine-made; the spread is +-4%, from a cheap counter hash. */
float kb_audio_runtime_pitch(const kb_audio_event *event,uint32_t serial)
{
    if(!event||(event->family==0&&event->cue!=KB_AUDIO_CUE_POCKET&&event->cue!=KB_AUDIO_CUE_SCRATCH))return 1.0f;
    uint32_t h=(serial+1u)*2654435761u^event->impulse_milli*40503u^(uint32_t)event->cue*977u;
    h^=h>>15;h*=2246822519u;h^=h>>13;
    return 1.0f+((float)(h%81u)-40.0f)/1000.0f;
}

void kb_audio_runtime_flush(kilix_game_audio*a,bool ready,kb_audio_frame*frame)
{
    static uint32_t serial;
    if(!frame)return;
    diag_add(&diag_submitted,frame->submitted);diag_add(&diag_coalesced,frame->coalesced);diag_add(&diag_dropped,frame->dropped);
    if(frame->overflowed)diag_add(&diag_overflow,1u);
    for(uint8_t i=0;i<frame->count;++i){
        const kb_audio_event*e=&frame->events[i];
        if(!ready||kilix_game_audio_play_pan(a,(uint32_t)e->cue,cue_bus(e->cue),(float)e->gain_milli/1000.0f,kb_audio_runtime_pitch(e,serial++),(float)e->pan_milli/1000.0f)<0)diag_add(&diag_playback_failed,1u);
    }
    kb_audio_frame_reset(frame);
}

void kb_audio_runtime_start_beds(kilix_game_audio*a,bool ready)
{if(!ready){diag_add(&diag_loop_failed,2u);return;}if(kilix_game_audio_loop(a,KB_AUDIO_CUE_AMBIENCE,KILIX_GAME_AUDIO_BUS_AMBIENCE,1.0f,1)<0)diag_add(&diag_loop_failed,1u);(void)kb_audio_runtime_set_music(a,true,KB_AUDIO_MUSIC_MATCH);}
bool kb_audio_runtime_set_music(kilix_game_audio*a,bool ready,kb_audio_music_scene scene)
{bool ok=ready&&a&&(scene==KB_AUDIO_MUSIC_TITLE||scene==KB_AUDIO_MUSIC_MATCH)&&kilix_game_audio_set_scene(a,(uint32_t)scene);if(!ok)diag_add(&diag_loop_failed,1u);return ok;}
kb_audio_cue kb_audio_runtime_toggle_cue(bool closing)
{return closing?KB_AUDIO_CUE_UI_BACK:KB_AUDIO_CUE_UI_CONFIRM;}

double kb_audio_runtime_roll_level(const kb_physics_world *w)
{
    if(!w)return 0;
    double sum=0;
    for(unsigned i=0;i<KB_MAX_BALLS;++i){
        const kb_ball*b=&w->balls[i];
        if(!b->active||b->pocketed)continue;
        if(b->position.z>w->profile.ball_radius*1.5)continue; /* airborne: no cloth contact */
        sum+=b->linear_velocity.x*b->linear_velocity.x+b->linear_velocity.y*b->linear_velocity.y;
    }
    double level=sqrt(sum)/2.2;
    return level>1?1:level;
}

bool kb_audio_runtime_roll(kilix_game_audio *a,bool ready,int *voice,double level)
{
    if(!a||!voice||!ready||!a->mixer_started)return false;
    if(!(level>0))level=0;
    if(level>1)level=1;
    if(*voice<0||!pcmmix_voice_active(&a->mixer,*voice)){
        if(level<=0)return true;
        *voice=kilix_game_audio_loop(a,KB_AUDIO_CUE_ROLL,KILIX_GAME_AUDIO_BUS_SFX,0.0f,1.0f);
        if(*voice<0){diag_add(&diag_loop_failed,1u);return false;}
    }
    float spec=1.0f;
    for(size_t i=0;i<kb_audio_runtime_cue_count;++i)if(kb_audio_runtime_cues[i].cue==KB_AUDIO_CUE_ROLL)spec=kb_audio_runtime_cues[i].gain;
    float gain=(float)pow(level,1.3)*spec*kilix_game_audio_bus_gain(a,KILIX_GAME_AUDIO_BUS_MASTER)*kilix_game_audio_bus_gain(a,KILIX_GAME_AUDIO_BUS_SFX);
    return pcmmix_voice_set(&a->mixer,*voice,gain,(float)(0.85+0.3*level));
}
