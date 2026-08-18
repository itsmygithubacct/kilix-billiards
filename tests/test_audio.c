#include "kb_audio.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    int16_t a[KB_AUDIO_MAX_SAMPLES], b[KB_AUDIO_MAX_SAMPLES];
    size_t i, na = 0, nb = 0;
    assert(KB_AUDIO_CUE_MUSIC==21&&KB_AUDIO_CUE_UI_BACK==22&&
           KB_AUDIO_CUE_TITLE_MUSIC==23&&KB_AUDIO_CUE_MATCH_MUSIC==24);
    for (i = 0; i < KB_AUDIO_CUE_COUNT; ++i) {
        FILE *f;
        unsigned char header[44];
        const char *path = "/tmp/kb-audio-test.wav";
        assert(kb_audio_cue_samples((kb_audio_cue)i) > 0u);
        assert(strcmp(kb_audio_cue_name((kb_audio_cue)i), "invalid") != 0);
        assert(kb_audio_synthesize((kb_audio_cue)i, 80u, a,
                                   KB_AUDIO_MAX_SAMPLES, &na));
        assert(kb_audio_synthesize((kb_audio_cue)i, 80u, b,
                                   KB_AUDIO_MAX_SAMPLES, &nb));
        assert(na == nb && memcmp(a, b, na * sizeof(*a)) == 0);
        assert(kb_audio_write_wav(path, (kb_audio_cue)i, 80u));
        f = fopen(path, "rb"); assert(f != NULL);
        assert(fread(header, 1u, sizeof(header), f) == sizeof(header));
        assert(memcmp(header, "RIFF", 4u) == 0 && memcmp(header + 8u, "WAVE", 4u) == 0);
        assert(header[22] == 1u && header[23] == 0u);
        assert(fclose(f) == 0); assert(remove(path) == 0);
    }
    assert(!kb_audio_synthesize(KB_AUDIO_CUE_COUNT, 80u, a,
                                KB_AUDIO_MAX_SAMPLES, &na));
    assert(!kb_audio_synthesize(KB_AUDIO_CUE_BREAK, 101u, a,
                                KB_AUDIO_MAX_SAMPLES, &na));
    assert(kb_audio_synthesize(KB_AUDIO_CUE_TITLE_MUSIC,80u,a,KB_AUDIO_MAX_SAMPLES,&na));
    assert(kb_audio_synthesize(KB_AUDIO_CUE_MATCH_MUSIC,80u,b,KB_AUDIO_MAX_SAMPLES,&nb));
    assert(na==nb&&memcmp(a,b,na*sizeof(*a))!=0);
    assert(kb_audio_impact_cue(KB_AUDIO_IMPACT_CUE,349u)==KB_AUDIO_CUE_CUE_SOFT);
    assert(kb_audio_impact_cue(KB_AUDIO_IMPACT_CUE,350u)==KB_AUDIO_CUE_CUE_MEDIUM);
    assert(kb_audio_impact_cue(KB_AUDIO_IMPACT_BALL,1199u)==KB_AUDIO_CUE_BALL_CONTACT_MEDIUM);
    assert(kb_audio_impact_cue(KB_AUDIO_IMPACT_BALL,1200u)==KB_AUDIO_CUE_BALL_CONTACT_HARD);
    assert(kb_audio_impact_cue(KB_AUDIO_IMPACT_CUSHION,0u)==KB_AUDIO_CUE_CUSHION_SOFT);
    assert(kb_audio_impact_cue(KB_AUDIO_IMPACT_FAMILY_COUNT,1u)==KB_AUDIO_CUE_COUNT);
    assert(kb_audio_impulse_gain(0u)==200u&&kb_audio_impulse_gain(1600u)==1000u);
    assert(kb_audio_impulse_gain(UINT32_MAX)==1000u);
    assert(kb_audio_world_pan(-2500,2000)==-1000);
    assert(kb_audio_world_pan(-1000,2000)==-500);
    assert(kb_audio_world_pan(1000,2000)==500);
    assert(kb_audio_world_pan(2500,2000)==1000);
    assert(kb_audio_world_pan(100,0)==0);
    {
        kb_audio_frame frame;
        kb_audio_frame_reset(&frame);
        assert(kb_audio_frame_add_impact(&frame,KB_AUDIO_IMPACT_BALL,200u,-500,2000));
        assert(kb_audio_frame_add_impact(&frame,KB_AUDIO_IMPACT_BALL,1500u,1000,2000));
        assert(frame.count==1u&&frame.events[0].cue==KB_AUDIO_CUE_BALL_CONTACT_HARD);
        assert(frame.events[0].gain_milli==950u&&frame.events[0].pan_milli==500);
        assert(kb_audio_frame_add_impact(&frame,KB_AUDIO_IMPACT_CUSHION,500u,-1000,2000));
        assert(frame.count==2u&&frame.events[1].cue==KB_AUDIO_CUE_CUSHION_MEDIUM);
        assert(kb_audio_frame_add_cue(&frame,KB_AUDIO_CUE_POCKET,600u,-200));
        assert(kb_audio_frame_add_cue(&frame,KB_AUDIO_CUE_POCKET,800u,300));
        assert(frame.count==3u&&frame.events[2].gain_milli==800u&&
               frame.events[2].pan_milli==300);
        assert(!kb_audio_frame_add_cue(&frame,KB_AUDIO_CUE_POCKET,1001u,0));
        {static const kb_audio_cue fill[]={KB_AUDIO_CUE_TURN,KB_AUDIO_CUE_LOSS,
          KB_AUDIO_CUE_UI_MOVE,KB_AUDIO_CUE_UI_CONFIRM,KB_AUDIO_CUE_AMBIENCE};
         for(i=0;i<sizeof fill/sizeof fill[0];++i)
            assert(kb_audio_frame_add_cue(&frame,fill[i],500u,0));}
        assert(!kb_audio_frame_add_cue(&frame,KB_AUDIO_CUE_MUSIC,500u,0));
        assert(frame.overflowed&&frame.count==KB_AUDIO_FRAME_CAPACITY);
    }
    return 0;
}
