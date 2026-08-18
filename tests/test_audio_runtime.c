#include "kb_audio_runtime.h"

#include <assert.h>

int main(void)
{kb_physics_world w;kb_audio_frame frame;kb_physics_world_init(&w,NULL);kb_audio_frame_reset(&frame);w.event_count=4;w.balls[1].position.x=-.5;w.balls[2].position.x=.5;w.events[0]=(kb_physics_event){KB_EVENT_BALL_BALL,1,2,0,.2};w.events[1]=(kb_physics_event){KB_EVENT_BALL_BALL,1,2,0,1.4};w.events[2]=(kb_physics_event){KB_EVENT_CUSHION,2,1,0,.5};w.events[3]=(kb_physics_event){KB_EVENT_POCKET,0,2,0,0};kb_audio_runtime_add_world_events(&frame,&w);assert(frame.count==3);assert(frame.events[0].cue==KB_AUDIO_CUE_BALL_CONTACT_HARD&&frame.events[0].impulse_milli==1400);assert(frame.events[1].cue==KB_AUDIO_CUE_CUSHION_MEDIUM&&frame.events[1].pan_milli>0);assert(frame.events[2].cue==KB_AUDIO_CUE_SCRATCH);kb_audio_frame_reset(&frame);w.balls[0].linear_velocity.x=2;kb_audio_runtime_add_strike(&frame,&w,false);assert(frame.count==1&&frame.events[0].cue==KB_AUDIO_CUE_CUE_SOFT);kb_audio_runtime_add_strike(&frame,&w,true);assert(frame.count==2&&frame.events[1].cue==KB_AUDIO_CUE_BREAK);assert(kb_audio_runtime_cue_count==KB_AUDIO_CUE_COUNT);return 0;}
