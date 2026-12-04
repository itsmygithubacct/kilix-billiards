#include "kb_audio_runtime.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

static long energy(const int16_t *pcm,size_t frames,size_t channel)
{long total=0;for(size_t i=0;i<frames;++i){long v=pcm[i*2u+channel];total+=v<0?-v:v;}return total;}

static void check_runtime_pan(void)
{static const int16_t tone[8]={8000,8000,8000,8000,8000,8000,8000,8000};pcmmix_sample sample={tone,8u};kilix_game_audio audio;pcmmix_options options;kb_audio_frame frame;int16_t pcm[16]={0};memset(&audio,0,sizeof audio);pcmmix_options_init(&options);options.offline=true;options.soft_clip=false;options.output_channels=2u;assert(pcmmix_start(&audio.mixer,&options));assert(pcmmix_bank_init(&audio.bank,KB_AUDIO_CUE_COUNT,1u));assert(pcmmix_bank_set_borrowed(&audio.bank,KB_AUDIO_CUE_POCKET,0u,&sample,1.0f,1.0f));for(size_t i=0;i<KILIX_GAME_AUDIO_BUS_COUNT;++i)audio.buses[i].gain=1.0f;audio.ready=true;audio.mixer_started=true;kb_audio_frame_reset(&frame);assert(kb_audio_frame_add_cue(&frame,KB_AUDIO_CUE_POCKET,1000u,-1000));kb_audio_runtime_flush(&audio,true,&frame);assert(frame.count==0u);pcmmix_mix_block(&audio.mixer,pcm,8u);assert(energy(pcm,8u,0u)>0&&energy(pcm,8u,1u)==0);pcmmix_stop(&audio.mixer);pcmmix_bank_clear(&audio.bank);}

static void check_diagnostics(void)
{
    kb_audio_frame frame;
    kilix_game_audio unavailable={0};
    kb_audio_runtime_diagnostics before,after;
    before=kb_audio_runtime_get_diagnostics();
    kb_audio_frame_reset(&frame);
    for(size_t i=0;i<KB_AUDIO_FRAME_CAPACITY;++i)assert(kb_audio_frame_add_cue(&frame,(kb_audio_cue)i,500u,0));
    assert(kb_audio_frame_add_cue(&frame,KB_AUDIO_CUE_BREAK,700u,100));
    assert(!kb_audio_frame_add_cue(&frame,KB_AUDIO_CUE_POWER_TICK,500u,0));
    assert(frame.submitted==KB_AUDIO_FRAME_CAPACITY+2u&&frame.coalesced==1u&&frame.dropped==1u&&frame.overflowed);
    kb_audio_runtime_flush(NULL,false,&frame);
    assert(frame.count==0u&&!frame.overflowed&&frame.submitted==0u);
    assert(kb_audio_frame_add_cue(&frame,KB_AUDIO_CUE_POCKET,500u,0));
    kb_audio_runtime_flush(&unavailable,true,&frame);
    kb_audio_runtime_start_beds(NULL,false);
    kb_audio_runtime_start_beds(&unavailable,true);
    after=kb_audio_runtime_get_diagnostics();
    assert(after.submitted-before.submitted==KB_AUDIO_FRAME_CAPACITY+3u);
    assert(after.coalesced-before.coalesced==1u);
    assert(after.dropped-before.dropped==1u);
    assert(after.overflow-before.overflow==1u);
    assert(after.playback_failed-before.playback_failed==KB_AUDIO_FRAME_CAPACITY+1u);
    assert(after.loop_failed-before.loop_failed==4u);
}

/* The rolling loop follows the balls' speed and is silent at rest. */
static void check_roll(void)
{
    static const int16_t tone[64]={[0]=9000,[1]=9000,[2]=9000,[3]=9000};
    pcmmix_sample sample={tone,64u};
    kilix_game_audio audio={0};
    pcmmix_options options=kb_audio_runtime_mixer_options();
    kb_physics_world w;
    int voice=-1;
    assert(options.sample_rate==KB_AUDIO_SAMPLE_RATE&&options.output_channels==2u&&options.max_voices>=24u);
    options.offline=true;
    kb_physics_world_init(&w,NULL);
    kb_physics_ball_set(&w,3,(kb_vec3){0,0,0});
    assert(kb_audio_runtime_roll_level(&w)==0.0);
    w.balls[3].linear_velocity.x=1.1;
    double slow=kb_audio_runtime_roll_level(&w);
    w.balls[3].linear_velocity.x=4.0;
    double fast=kb_audio_runtime_roll_level(&w);
    assert(slow>0.3&&slow<0.7&&fast==1.0);
    assert(pcmmix_bank_init(&audio.bank,KB_AUDIO_CUE_COUNT,1u));
    assert(pcmmix_bank_set_borrowed(&audio.bank,KB_AUDIO_CUE_ROLL,0u,&sample,1,1));
    assert(pcmmix_start(&audio.mixer,&options));
    audio.mixer_started=true;audio.ready=true;
    for(size_t i=0;i<KILIX_GAME_AUDIO_BUS_COUNT;++i)audio.buses[i].gain=1;
    assert(kb_audio_runtime_roll(&audio,true,&voice,0.0)&&voice<0); /* nothing started at rest */
    assert(kb_audio_runtime_roll(&audio,true,&voice,0.5)&&voice>=0);
    assert(pcmmix_voice_active(&audio.mixer,voice));
    int16_t pcm[2*64];
    pcmmix_mix_block(&audio.mixer,pcm,64u);
    assert(pcm[0]!=0);
    assert(!kb_audio_runtime_roll(&audio,false,&voice,0.5));
    kilix_game_audio_shutdown(&audio);
}

static void check_pitch(void)
{
    kb_audio_event click={KB_AUDIO_CUE_BALL_CONTACT_MEDIUM,500u,0,200u,(uint8_t)(KB_AUDIO_IMPACT_BALL+1)};
    kb_audio_event ui={KB_AUDIO_CUE_UI_MOVE,500u,0,0u,0u};
    float lo=2,hi=0;
    for(uint32_t i=0;i<500u;++i){float p=kb_audio_runtime_pitch(&click,i);if(p<lo)lo=p;if(p>hi)hi=p;}
    assert(lo>=0.959f&&hi<=1.041f&&hi-lo>0.05f);
    assert(kb_audio_runtime_pitch(&ui,7u)==1.0f);
}

static void check_music_scenes(void)
{static const int16_t tone[8]={4000,4000,4000,4000,4000,4000,4000,4000};pcmmix_sample sample={tone,8u};kilix_game_audio audio={0};pcmmix_options options;pcmmix_options_init(&options);options.offline=true;options.output_channels=2u;assert(pcmmix_bank_init(&audio.bank,KB_AUDIO_CUE_COUNT,1u));assert(pcmmix_bank_set_borrowed(&audio.bank,KB_AUDIO_CUE_TITLE_MUSIC,0u,&sample,1,1));assert(pcmmix_bank_set_borrowed(&audio.bank,KB_AUDIO_CUE_MATCH_MUSIC,0u,&sample,1,1));assert(pcmmix_start(&audio.mixer,&options));audio.mixer_started=true;audio.ready=true;audio.scenes=kb_audio_runtime_scenes;audio.scene_count=kb_audio_runtime_scene_count;for(size_t i=0;i<KILIX_GAME_AUDIO_BUS_COUNT;++i)audio.buses[i].gain=1;assert(kb_audio_runtime_scene_count==2u);assert(kb_audio_runtime_scenes[0].cue==KB_AUDIO_CUE_TITLE_MUSIC&&kb_audio_runtime_scenes[1].cue==KB_AUDIO_CUE_MATCH_MUSIC);assert(kb_audio_runtime_set_music(&audio,true,KB_AUDIO_MUSIC_TITLE)&&audio.current_scene==KB_AUDIO_MUSIC_TITLE);assert(kb_audio_runtime_set_music(&audio,true,KB_AUDIO_MUSIC_MATCH)&&audio.current_scene==KB_AUDIO_MUSIC_MATCH);kilix_game_audio_shutdown(&audio);assert(kb_audio_runtime_toggle_cue(false)==KB_AUDIO_CUE_UI_CONFIRM);assert(kb_audio_runtime_toggle_cue(true)==KB_AUDIO_CUE_UI_BACK);}

int main(void)
{
    kb_physics_world w;
    kb_audio_frame frame;
    kb_physics_world_init(&w,NULL);
    kb_audio_frame_reset(&frame);
    w.event_count=4;
    w.balls[1].position.x=-.5;
    w.balls[2].position.x=.5;
    w.events[0]=(kb_physics_event){KB_EVENT_BALL_BALL,1,2,0,.2};
    w.events[1]=(kb_physics_event){KB_EVENT_BALL_BALL,1,2,0,1.4};
    w.events[2]=(kb_physics_event){KB_EVENT_CUSHION,2,1,0,.3};
    w.events[3]=(kb_physics_event){KB_EVENT_POCKET,0,2,0,0};
    kb_audio_runtime_add_world_events(&frame,&w);
    assert(frame.count==4);
    assert(frame.events[0].cue==KB_AUDIO_CUE_BALL_CONTACT_MEDIUM&&frame.events[0].impulse_milli==200);
    assert(frame.events[1].cue==KB_AUDIO_CUE_BALL_CONTACT_HARD&&frame.events[1].impulse_milli==1400);
    assert(frame.events[2].cue==KB_AUDIO_CUE_CUSHION_MEDIUM&&frame.events[2].pan_milli>0);
    assert(frame.events[3].cue==KB_AUDIO_CUE_SCRATCH);
    /* the strike follows the shot's power */
    kb_audio_frame_reset(&frame);
    w.balls[0].linear_velocity.x=0.8;
    kb_audio_runtime_add_strike(&frame,&w,false);
    assert(frame.count==1&&frame.events[0].cue==KB_AUDIO_CUE_CUE_SOFT);
    uint16_t soft_gain=frame.events[0].gain_milli;
    kb_audio_frame_reset(&frame);
    w.balls[0].linear_velocity.x=2;
    kb_audio_runtime_add_strike(&frame,&w,false);
    assert(frame.count==1&&frame.events[0].cue==KB_AUDIO_CUE_CUE_MEDIUM&&frame.events[0].gain_milli>soft_gain);
    kb_audio_frame_reset(&frame);
    w.balls[0].linear_velocity.x=4.6;
    kb_audio_runtime_add_strike(&frame,&w,false);
    assert(frame.count==1&&frame.events[0].cue==KB_AUDIO_CUE_CUE_HARD&&frame.events[0].gain_milli==1000u);
    kb_audio_runtime_add_strike(&frame,&w,true);
    assert(frame.count==2&&frame.events[1].cue==KB_AUDIO_CUE_BREAK);
    assert(kb_audio_runtime_cue_count==KB_AUDIO_CUE_COUNT);
    for(size_t i=0;i<kb_audio_runtime_cue_count;++i)assert(kb_audio_runtime_cues[i].cue==i);
    check_runtime_pan();
    check_diagnostics();
    check_music_scenes();
    check_roll();
    check_pitch();
    return 0;
}
