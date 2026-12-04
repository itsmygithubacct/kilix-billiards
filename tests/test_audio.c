#include "kb_audio.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int16_t a[KB_AUDIO_MAX_SAMPLES], b[KB_AUDIO_MAX_SAMPLES];

static double rms(const int16_t *pcm, size_t n)
{
    double t = 0;
    for (size_t i = 0; i < n; ++i) t += (double)pcm[i] * pcm[i];
    return n ? sqrt(t / (double)n) : 0;
}

/* content/audio-cues.txt lists every cue with its length in samples. */
static void check_manifest(void)
{
    FILE *f = fopen("content/audio-cues.txt", "r");
    char line[128];
    unsigned seen = 0;
    bool rate = false;
    assert(f != NULL);
    while (fgets(line, sizeof line, f)) {
        char name[64];
        unsigned long samples;
        if (line[0] == '#') continue;
        if (strcmp(line, "sample_rate=44100\n") == 0) rate = true;
        if (sscanf(line, "%63[^=]=%lu", name, &samples) != 2) continue;
        for (size_t i = 0; i < KB_AUDIO_CUE_COUNT; ++i)
            if (strcmp(name, kb_audio_cue_name((kb_audio_cue)i)) == 0) {
                assert(samples == kb_audio_cue_samples((kb_audio_cue)i));
                ++seen;
            }
    }
    fclose(f);
    assert(rate && seen == KB_AUDIO_CUE_COUNT);
}

int main(void) {
    size_t i, na = 0, nb = 0;
    assert(KB_AUDIO_SAMPLE_RATE == 44100u);
    assert(KB_AUDIO_CUE_MUSIC==21&&KB_AUDIO_CUE_UI_BACK==22&&
           KB_AUDIO_CUE_TITLE_MUSIC==23&&KB_AUDIO_CUE_MATCH_MUSIC==24);
    assert(KB_AUDIO_CUE_ROLL==25&&KB_AUDIO_CUE_RACK==26&&KB_AUDIO_CUE_APPLAUSE==27&&
           KB_AUDIO_CUE_POWER_TICK==28);
    for (i = 0; i < KB_AUDIO_CUE_COUNT; ++i) {
        FILE *f;
        unsigned char header[44];
        const char *path = "build/kb-audio-test.wav";
        assert(kb_audio_cue_samples((kb_audio_cue)i) > 0u);
        assert(kb_audio_cue_samples((kb_audio_cue)i) <= KB_AUDIO_MAX_SAMPLES);
        assert(strcmp(kb_audio_cue_name((kb_audio_cue)i), "invalid") != 0);
        assert(kb_audio_synthesize((kb_audio_cue)i, 80u, a,
                                   KB_AUDIO_MAX_SAMPLES, &na));
        assert(kb_audio_synthesize((kb_audio_cue)i, 80u, b,
                                   KB_AUDIO_MAX_SAMPLES, &nb));
        assert(na == nb && memcmp(a, b, na * sizeof(*a)) == 0);
        /* every cue is audible, none is clipped flat */
        assert(rms(a, na) > 100.0);
        {
            size_t clipped = 0;
            for (size_t k = 0; k < na; ++k) clipped += a[k] == 32767 || a[k] == -32768;
            assert(clipped < 4u);
        }
        /* loops join without a jump; one-shots end in silence */
        if (kb_audio_cue_loops((kb_audio_cue)i)) assert(abs(a[na - 1] - a[0]) < 2500);
        else assert(abs(a[na - 1]) < 64);
        assert(kb_audio_write_wav(path, (kb_audio_cue)i, 80u));
        f = fopen(path, "rb"); assert(f != NULL);
        assert(fread(header, 1u, sizeof(header), f) == sizeof(header));
        assert(memcmp(header, "RIFF", 4u) == 0 && memcmp(header + 8u, "WAVE", 4u) == 0);
        assert(header[22] == 1u && header[23] == 0u);
        assert((header[24] | header[25] << 8 | header[26] << 16) == 44100);
        assert(fclose(f) == 0); assert(remove(path) == 0);
    }
    assert(!kb_audio_synthesize(KB_AUDIO_CUE_COUNT, 80u, a,
                                KB_AUDIO_MAX_SAMPLES, &na));
    assert(!kb_audio_synthesize(KB_AUDIO_CUE_BREAK, 101u, a,
                                KB_AUDIO_MAX_SAMPLES, &na));
    assert(kb_audio_synthesize(KB_AUDIO_CUE_TITLE_MUSIC,80u,a,KB_AUDIO_MAX_SAMPLES,&na));
    assert(kb_audio_synthesize(KB_AUDIO_CUE_MATCH_MUSIC,80u,b,KB_AUDIO_MAX_SAMPLES,&nb));
    assert(na!=nb||memcmp(a,b,na*sizeof(*a))!=0);
    /* hard hits are louder than soft ones */
    assert(kb_audio_synthesize(KB_AUDIO_CUE_BALL_CONTACT_SOFT,90u,a,KB_AUDIO_MAX_SAMPLES,&na));
    assert(kb_audio_synthesize(KB_AUDIO_CUE_BALL_CONTACT_HARD,90u,b,KB_AUDIO_MAX_SAMPLES,&nb));
    assert(rms(b,nb)>rms(a,na));
    check_manifest();

    /* cue strikes: by power; contacts and cushions: by measured impulse */
    assert(kb_audio_impact_cue(KB_AUDIO_IMPACT_CUE,259u)==KB_AUDIO_CUE_CUE_SOFT);
    assert(kb_audio_impact_cue(KB_AUDIO_IMPACT_CUE,260u)==KB_AUDIO_CUE_CUE_MEDIUM);
    assert(kb_audio_impact_cue(KB_AUDIO_IMPACT_BALL,79u)==KB_AUDIO_CUE_BALL_CONTACT_SOFT);
    assert(kb_audio_impact_cue(KB_AUDIO_IMPACT_BALL,449u)==KB_AUDIO_CUE_BALL_CONTACT_MEDIUM);
    assert(kb_audio_impact_cue(KB_AUDIO_IMPACT_BALL,450u)==KB_AUDIO_CUE_BALL_CONTACT_HARD);
    assert(kb_audio_impact_cue(KB_AUDIO_IMPACT_CUSHION,0u)==KB_AUDIO_CUE_CUSHION_SOFT);
    assert(kb_audio_impact_cue(KB_AUDIO_IMPACT_CUSHION,480u)==KB_AUDIO_CUE_CUSHION_HARD);
    assert(kb_audio_impact_cue(KB_AUDIO_IMPACT_FAMILY_COUNT,1u)==KB_AUDIO_CUE_COUNT);
    /* logarithmic loudness: quiet kisses stay audible, louder hits rise */
    assert(kb_audio_impulse_gain(0u)==160u&&kb_audio_impulse_gain(1200u)==1000u);
    assert(kb_audio_impulse_gain(UINT32_MAX)==1000u);
    assert(kb_audio_impulse_gain(10u)>200u&&kb_audio_impulse_gain(133u)>520u&&kb_audio_impulse_gain(133u)<640u);
    for (uint32_t imp = 0; imp < 1300u; imp += 7u) assert(kb_audio_impulse_gain(imp + 7u) >= kb_audio_impulse_gain(imp));
    assert(kb_audio_world_pan(-2500,2000)==-1000);
    assert(kb_audio_world_pan(-1000,2000)==-500);
    assert(kb_audio_world_pan(1000,2000)==500);
    assert(kb_audio_world_pan(2500,2000)==1000);
    assert(kb_audio_world_pan(100,0)==0);
    {
        kb_audio_frame frame;
        kb_audio_frame_reset(&frame);
        /* up to three contacts of a family per frame, then the strongest win */
        assert(kb_audio_frame_add_impact(&frame,KB_AUDIO_IMPACT_BALL,200u,-500,2000));
        assert(kb_audio_frame_add_impact(&frame,KB_AUDIO_IMPACT_BALL,1500u,1000,2000));
        assert(kb_audio_frame_add_impact(&frame,KB_AUDIO_IMPACT_BALL,40u,0,2000));
        assert(frame.count==3u&&frame.events[1].cue==KB_AUDIO_CUE_BALL_CONTACT_HARD);
        assert(frame.events[1].gain_milli==1000u&&frame.events[1].pan_milli==500);
        assert(kb_audio_frame_add_impact(&frame,KB_AUDIO_IMPACT_BALL,300u,200,2000));
        assert(frame.count==3u&&frame.coalesced==1u&&frame.events[2].impulse_milli==300u);
        assert(kb_audio_frame_add_impact(&frame,KB_AUDIO_IMPACT_BALL,10u,200,2000));
        assert(frame.count==3u&&frame.coalesced==2u&&frame.events[0].impulse_milli==200u);
        assert(kb_audio_frame_add_impact(&frame,KB_AUDIO_IMPACT_CUSHION,300u,-1000,2000));
        assert(frame.count==4u&&frame.events[3].cue==KB_AUDIO_CUE_CUSHION_MEDIUM);
        assert(kb_audio_frame_add_cue(&frame,KB_AUDIO_CUE_POCKET,600u,-200));
        assert(kb_audio_frame_add_cue(&frame,KB_AUDIO_CUE_POCKET,800u,300));
        assert(frame.count==5u&&frame.events[4].gain_milli==800u&&
               frame.events[4].pan_milli==300);
        assert(!kb_audio_frame_add_cue(&frame,KB_AUDIO_CUE_POCKET,1001u,0));
        {static const kb_audio_cue fill[]={KB_AUDIO_CUE_TURN,KB_AUDIO_CUE_LOSS,KB_AUDIO_CUE_UI_MOVE,
          KB_AUDIO_CUE_UI_CONFIRM,KB_AUDIO_CUE_AMBIENCE,KB_AUDIO_CUE_WIN,KB_AUDIO_CUE_FOUL,KB_AUDIO_CUE_RACK,
          KB_AUDIO_CUE_APPLAUSE,KB_AUDIO_CUE_POWER_TICK,KB_AUDIO_CUE_SCRATCH};
         for(i=0;i<sizeof fill/sizeof fill[0];++i)
            assert(kb_audio_frame_add_cue(&frame,fill[i],500u,0));}
        assert(!kb_audio_frame_add_cue(&frame,KB_AUDIO_CUE_MUSIC,500u,0));
        assert(frame.overflowed&&frame.count==KB_AUDIO_FRAME_CAPACITY);
    }
    puts("audio tests passed");
    return 0;
}
