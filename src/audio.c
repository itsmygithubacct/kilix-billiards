#include "kb_audio.h"

#include <stdio.h>
#include <stdlib.h>

static const uint32_t durations[KB_AUDIO_CUE_COUNT] = {
    7200u,2400u,3600u,9600u,12000u,24000u,
    1800u,2400u,3600u,1800u,2400u,3200u,2400u,3600u,4800u,12000u,7200u,
    24000u,1200u,2400u,48000u,48000u,2400u,48000u,48000u
};

const char *kb_audio_cue_name(kb_audio_cue cue) {
    static const char *const names[KB_AUDIO_CUE_COUNT] = {
        "break","ball-contact","cushion","pocket","foul","win",
        "cue-soft","cue-medium","cue-hard","ball-contact-soft",
        "ball-contact-medium","ball-contact-hard","cushion-soft","cushion-medium","cushion-hard","scratch",
        "turn","loss","ui-move","ui-confirm","ambience","music",
        "ui-back","title-music","match-music"
    };
    return cue < KB_AUDIO_CUE_COUNT ? names[cue] : "invalid";
}

size_t kb_audio_cue_samples(kb_audio_cue cue) {
    return cue < KB_AUDIO_CUE_COUNT ? durations[cue] : 0u;
}

static int32_t triangle(uint32_t phase) {
    uint32_t x = phase >> 16;
    return x < 32768u ? (int32_t)(x * 2u) - 32768 :
                        98303 - (int32_t)(x * 2u);
}

static uint32_t advance(uint32_t *phase, uint32_t hz) {
    *phase += (uint32_t)(((uint64_t)hz << 32) / KB_AUDIO_SAMPLE_RATE);
    return *phase;
}

bool kb_audio_synthesize(kb_audio_cue cue, uint8_t volume, int16_t *out,
                         size_t cap, size_t *written) {
    size_t count = kb_audio_cue_samples(cue), i;
    uint32_t p1 = 0, p2 = 0, noise = 0x9e3779b9u ^ (uint32_t)cue;
    if (written) *written = 0;
    if (!out || !written || volume > 100u || count == 0u || cap < count) return false;
    for (i = 0; i < count; ++i) {
        uint32_t remaining = (uint32_t)(count - i);
        int32_t envelope = (int32_t)((remaining * 32767u) / count);
        int32_t sample = 0;
        noise ^= noise << 13; noise ^= noise >> 17; noise ^= noise << 5;
        switch (cue) {
        case KB_AUDIO_CUE_BREAK: case KB_AUDIO_CUE_CUE_HARD:
            sample = triangle(advance(&p1, 170u)) / 2 + ((int32_t)(noise >> 16) - 32768) / 2;
            envelope = (envelope * envelope) / 32767;
            break;
        case KB_AUDIO_CUE_CUE_SOFT: case KB_AUDIO_CUE_CUE_MEDIUM:
            sample = (triangle(advance(&p1,cue==KB_AUDIO_CUE_CUE_SOFT?150u:175u))*3)/4;
            envelope = (envelope * envelope) / 32767;
            break;
        case KB_AUDIO_CUE_BALL_CONTACT: case KB_AUDIO_CUE_BALL_CONTACT_SOFT:
        case KB_AUDIO_CUE_BALL_CONTACT_MEDIUM:
        case KB_AUDIO_CUE_BALL_CONTACT_HARD:
            sample = triangle(advance(&p1,cue==KB_AUDIO_CUE_BALL_CONTACT_SOFT?720u:
                                      cue==KB_AUDIO_CUE_BALL_CONTACT_HARD?1080u:880u));
            envelope = (envelope * envelope) / 32767;
            break;
        case KB_AUDIO_CUE_CUSHION: case KB_AUDIO_CUE_CUSHION_SOFT:
        case KB_AUDIO_CUE_CUSHION_MEDIUM:
        case KB_AUDIO_CUE_CUSHION_HARD: {
            uint32_t base=cue==KB_AUDIO_CUE_CUSHION_SOFT?220u:
                          cue==KB_AUDIO_CUE_CUSHION_HARD?310u:260u;
            sample = (triangle(advance(&p1,base))*3+triangle(advance(&p2,base*3u/2u)))/4;
            break;
        }
        case KB_AUDIO_CUE_POCKET:
            sample = (triangle(advance(&p1, 120u)) + triangle(advance(&p2, 180u))) / 2;
            break;
        case KB_AUDIO_CUE_FOUL:
            sample = (triangle(advance(&p1, i < count / 2u ? 220u : 165u)) * 3) / 4;
            break;
        case KB_AUDIO_CUE_SCRATCH:
            sample=(triangle(advance(&p1,i<count/3u?150u:105u))*2+
                    ((int32_t)(noise>>16)-32768))/5;break;
        case KB_AUDIO_CUE_WIN: {
            static const uint16_t notes[] = {262u, 330u, 392u, 523u};
            size_t note = (i * 4u) / count;
            sample = (triangle(advance(&p1, notes[note])) * 3) / 4;
            envelope = 24576 + envelope / 4;
            break;
        }
        case KB_AUDIO_CUE_TURN:
            sample=triangle(advance(&p1,i<count/2u?330u:440u))/2;break;
        case KB_AUDIO_CUE_LOSS:
            sample=triangle(advance(&p1,i<count/3u?294u:i<count*2u/3u?247u:196u))/2;break;
        case KB_AUDIO_CUE_UI_MOVE:
            sample=triangle(advance(&p1,660u))/3;envelope=(envelope*envelope)/32767;break;
        case KB_AUDIO_CUE_UI_CONFIRM:
            sample=(triangle(advance(&p1,523u))+triangle(advance(&p2,784u)))/3;break;
        case KB_AUDIO_CUE_UI_BACK:
            sample=(triangle(advance(&p1,392u))+triangle(advance(&p2,262u)))/3;break;
        case KB_AUDIO_CUE_AMBIENCE:
            sample=((int32_t)(noise>>16)-32768)/16+triangle(advance(&p1,55u))/24;
            envelope=32767;break;
        case KB_AUDIO_CUE_MUSIC: {
            static const uint16_t notes[]={131u,165u,196u,165u,147u,175u,220u,175u};
            sample=(triangle(advance(&p1,notes[(i*8u)/count]))*2+
                    triangle(advance(&p2,notes[(i*8u)/count]*2u)))/8;
            envelope=28672;break;
        }
        case KB_AUDIO_CUE_TITLE_MUSIC: {
            static const uint16_t notes[]={196u,247u,294u,392u,330u,294u,247u,220u};
            uint16_t note=notes[(i*8u)/count];
            sample=(triangle(advance(&p1,note))*2+triangle(advance(&p2,note*2u)))/8;
            envelope=28672;break;
        }
        case KB_AUDIO_CUE_MATCH_MUSIC: {
            static const uint16_t notes[]={110u,147u,165u,147u,123u,165u,196u,165u};
            uint16_t note=notes[(i*8u)/count];
            sample=(triangle(advance(&p1,note))*2+triangle(advance(&p2,note*3u/2u)))/9;
            envelope=27648;break;
        }
        default: return false;
        }
        sample = (sample * envelope) / 32767;
        sample = (sample * (int32_t)volume) / 100;
        if (sample > 32767) sample = 32767;
        if (sample < -32768) sample = -32768;
        out[i] = (int16_t)sample;
    }
    *written = count;
    return true;
}

kb_audio_cue kb_audio_impact_cue(kb_audio_impact_family family,uint32_t impulse)
{
    unsigned level=impulse<350u?0u:impulse<1200u?1u:2u;
    static const kb_audio_cue cues[KB_AUDIO_IMPACT_FAMILY_COUNT][3]={
      {KB_AUDIO_CUE_CUE_SOFT,KB_AUDIO_CUE_CUE_MEDIUM,KB_AUDIO_CUE_CUE_HARD},
      {KB_AUDIO_CUE_BALL_CONTACT_SOFT,KB_AUDIO_CUE_BALL_CONTACT_MEDIUM,KB_AUDIO_CUE_BALL_CONTACT_HARD},
      {KB_AUDIO_CUE_CUSHION_SOFT,KB_AUDIO_CUE_CUSHION_MEDIUM,KB_AUDIO_CUE_CUSHION_HARD}};
    return family<KB_AUDIO_IMPACT_FAMILY_COUNT?cues[family][level]:KB_AUDIO_CUE_COUNT;
}

uint16_t kb_audio_impulse_gain(uint32_t impulse)
{uint32_t gain=200u+(impulse>1600u?800u:impulse/2u);return (uint16_t)gain;}

int16_t kb_audio_world_pan(int32_t x,int32_t half_width)
{if(half_width<=0)return 0;int64_t pan=(int64_t)x*1000/half_width;if(pan>1000)pan=1000;if(pan<-1000)pan=-1000;return (int16_t)pan;}

void kb_audio_frame_reset(kb_audio_frame*frame){if(frame)*frame=(kb_audio_frame){0};}
static void frame_count_add(uint32_t*value){if(*value<UINT32_MAX)++*value;}

bool kb_audio_frame_add_cue(kb_audio_frame*frame,kb_audio_cue cue,uint16_t gain,int16_t pan)
{if(!frame||cue>=KB_AUDIO_CUE_COUNT||gain>1000u||pan < -1000||pan > 1000)return false;frame_count_add(&frame->submitted);for(uint8_t i=0;i<frame->count;++i)if(frame->events[i].cue==cue){frame_count_add(&frame->coalesced);if(gain>frame->events[i].gain_milli){frame->events[i].gain_milli=gain;frame->events[i].pan_milli=pan;}return true;}if(frame->count>=KB_AUDIO_FRAME_CAPACITY){frame->overflowed=true;frame_count_add(&frame->dropped);return false;}frame->events[frame->count++]=(kb_audio_event){cue,gain,pan,0};return true;}

bool kb_audio_frame_add_impact(kb_audio_frame*frame,kb_audio_impact_family family,
                               uint32_t impulse,int32_t x,int32_t half_width)
{kb_audio_cue cue=kb_audio_impact_cue(family,impulse);if(!frame||cue>=KB_AUDIO_CUE_COUNT)return false;frame_count_add(&frame->submitted);for(uint8_t i=0;i<frame->count;++i){kb_audio_cue prior=kb_audio_impact_cue(family,frame->events[i].impulse_milli);if(frame->events[i].impulse_milli&&frame->events[i].cue==prior){frame_count_add(&frame->coalesced);if(impulse>frame->events[i].impulse_milli)frame->events[i]=(kb_audio_event){cue,kb_audio_impulse_gain(impulse),kb_audio_world_pan(x,half_width),impulse};return true;}}if(frame->count>=KB_AUDIO_FRAME_CAPACITY){frame->overflowed=true;frame_count_add(&frame->dropped);return false;}frame->events[frame->count++]=(kb_audio_event){cue,kb_audio_impulse_gain(impulse),kb_audio_world_pan(x,half_width),impulse};return true;}

static bool put_u16(FILE *f, uint16_t v) {
    unsigned char b[2] = {(unsigned char)v, (unsigned char)(v >> 8)};
    return fwrite(b, 1u, sizeof(b), f) == sizeof(b);
}
static bool put_u32(FILE *f, uint32_t v) {
    unsigned char b[4] = {(unsigned char)v, (unsigned char)(v >> 8),
        (unsigned char)(v >> 16), (unsigned char)(v >> 24)};
    return fwrite(b, 1u, sizeof(b), f) == sizeof(b);
}

bool kb_audio_write_wav(const char *path, kb_audio_cue cue, uint8_t volume) {
    size_t count = kb_audio_cue_samples(cue), written = 0, i;
    int16_t *pcm;
    FILE *f;
    bool ok = false;
    if (!path || count == 0u || count > KB_AUDIO_MAX_SAMPLES) return false;
    pcm = malloc(count * sizeof(*pcm));
    if (!pcm || !kb_audio_synthesize(cue, volume, pcm, count, &written)) {
        free(pcm); return false;
    }
    f = fopen(path, "wb");
    if (!f) { free(pcm); return false; }
    ok = fwrite("RIFF", 1u, 4u, f) == 4u && put_u32(f, 36u + (uint32_t)count * 2u) &&
         fwrite("WAVEfmt ", 1u, 8u, f) == 8u && put_u32(f, 16u) &&
         put_u16(f, 1u) && put_u16(f, 1u) && put_u32(f, KB_AUDIO_SAMPLE_RATE) &&
         put_u32(f, KB_AUDIO_SAMPLE_RATE * 2u) && put_u16(f, 2u) && put_u16(f, 16u) &&
         fwrite("data", 1u, 4u, f) == 4u && put_u32(f, (uint32_t)count * 2u);
    for (i = 0; ok && i < count; ++i) ok = put_u16(f, (uint16_t)pcm[i]);
    if (fclose(f) != 0) ok = false;
    free(pcm);
    if (!ok) remove(path);
    return ok;
}
