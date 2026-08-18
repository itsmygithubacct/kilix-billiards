#include "kb_audio_runtime.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

static long energy(const int16_t *pcm,size_t frames,size_t channel)
{long total=0;for(size_t i=0;i<frames;++i){long v=pcm[i*2u+channel];total+=v<0?-v:v;}return total;}

static void check_runtime_pan(void)
{static const int16_t tone[8]={8000,8000,8000,8000,8000,8000,8000,8000};pcmmix_sample sample={tone,8u};kilix_game_audio audio;pcmmix_options options;kb_audio_frame frame;int16_t pcm[16]={0};memset(&audio,0,sizeof audio);pcmmix_options_init(&options);options.offline=true;options.soft_clip=false;options.output_channels=2u;assert(pcmmix_start(&audio.mixer,&options));assert(pcmmix_bank_init(&audio.bank,KB_AUDIO_CUE_COUNT,1u));assert(pcmmix_bank_set_borrowed(&audio.bank,KB_AUDIO_CUE_POCKET,0u,&sample,1.0f,1.0f));for(size_t i=0;i<KILIX_GAME_AUDIO_BUS_COUNT;++i)audio.buses[i].gain=1.0f;audio.ready=true;audio.mixer_started=true;kb_audio_frame_reset(&frame);assert(kb_audio_frame_add_cue(&frame,KB_AUDIO_CUE_POCKET,1000u,-1000));kb_audio_runtime_flush(&audio,true,&frame);assert(frame.count==0u);pcmmix_mix_block(&audio.mixer,pcm,8u);assert(energy(pcm,8u,0u)>0&&energy(pcm,8u,1u)==0);pcmmix_stop(&audio.mixer);pcmmix_bank_clear(&audio.bank);}

int main(void)
{kb_physics_world w;kb_audio_frame frame;kb_physics_world_init(&w,NULL);kb_audio_frame_reset(&frame);w.event_count=4;w.balls[1].position.x=-.5;w.balls[2].position.x=.5;w.events[0]=(kb_physics_event){KB_EVENT_BALL_BALL,1,2,0,.2};w.events[1]=(kb_physics_event){KB_EVENT_BALL_BALL,1,2,0,1.4};w.events[2]=(kb_physics_event){KB_EVENT_CUSHION,2,1,0,.5};w.events[3]=(kb_physics_event){KB_EVENT_POCKET,0,2,0,0};kb_audio_runtime_add_world_events(&frame,&w);assert(frame.count==3);assert(frame.events[0].cue==KB_AUDIO_CUE_BALL_CONTACT_HARD&&frame.events[0].impulse_milli==1400);assert(frame.events[1].cue==KB_AUDIO_CUE_CUSHION_MEDIUM&&frame.events[1].pan_milli>0);assert(frame.events[2].cue==KB_AUDIO_CUE_SCRATCH);kb_audio_frame_reset(&frame);w.balls[0].linear_velocity.x=2;kb_audio_runtime_add_strike(&frame,&w,false);assert(frame.count==1&&frame.events[0].cue==KB_AUDIO_CUE_CUE_SOFT);kb_audio_runtime_add_strike(&frame,&w,true);assert(frame.count==2&&frame.events[1].cue==KB_AUDIO_CUE_BREAK);assert(kb_audio_runtime_cue_count==KB_AUDIO_CUE_COUNT);check_runtime_pan();return 0;}
