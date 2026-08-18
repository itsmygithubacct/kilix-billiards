#ifndef KB_AUDIO_H
#define KB_AUDIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KB_AUDIO_SAMPLE_RATE 48000u
#define KB_AUDIO_MAX_SAMPLES 48000u
#define KB_AUDIO_FRAME_CAPACITY 8u

typedef enum kb_audio_cue {
    KB_AUDIO_CUE_BREAK = 0,
    KB_AUDIO_CUE_BALL_CONTACT,
    KB_AUDIO_CUE_CUSHION,
    KB_AUDIO_CUE_POCKET,
    KB_AUDIO_CUE_FOUL,
    KB_AUDIO_CUE_WIN,
    KB_AUDIO_CUE_CUE_SOFT,
    KB_AUDIO_CUE_CUE_MEDIUM,
    KB_AUDIO_CUE_CUE_HARD,
    KB_AUDIO_CUE_BALL_CONTACT_SOFT,
    KB_AUDIO_CUE_BALL_CONTACT_MEDIUM,
    KB_AUDIO_CUE_BALL_CONTACT_HARD,
    KB_AUDIO_CUE_CUSHION_SOFT,
    KB_AUDIO_CUE_CUSHION_MEDIUM,
    KB_AUDIO_CUE_CUSHION_HARD,
    KB_AUDIO_CUE_SCRATCH,
    KB_AUDIO_CUE_TURN,
    KB_AUDIO_CUE_LOSS,
    KB_AUDIO_CUE_UI_MOVE,
    KB_AUDIO_CUE_UI_CONFIRM,
    KB_AUDIO_CUE_AMBIENCE,
    KB_AUDIO_CUE_MUSIC,
    /* Appended for save/replay and bank-index compatibility with 0.2.0 RCs. */
    KB_AUDIO_CUE_UI_BACK,
    KB_AUDIO_CUE_TITLE_MUSIC,
    KB_AUDIO_CUE_MATCH_MUSIC,
    KB_AUDIO_CUE_COUNT
} kb_audio_cue;

typedef enum kb_audio_impact_family {
    KB_AUDIO_IMPACT_CUE=0,
    KB_AUDIO_IMPACT_BALL,
    KB_AUDIO_IMPACT_CUSHION,
    KB_AUDIO_IMPACT_FAMILY_COUNT
} kb_audio_impact_family;

typedef struct kb_audio_event {
    kb_audio_cue cue;
    uint16_t gain_milli;
    int16_t pan_milli;
    uint32_t impulse_milli;
} kb_audio_event;

typedef struct kb_audio_frame {
    kb_audio_event events[KB_AUDIO_FRAME_CAPACITY];
    uint8_t count;
    bool overflowed;
    uint32_t submitted;
    uint32_t coalesced;
    uint32_t dropped;
} kb_audio_frame;

const char *kb_audio_cue_name(kb_audio_cue cue);
size_t kb_audio_cue_samples(kb_audio_cue cue);
/* Synthesizes signed 16-bit mono PCM. Identical inputs produce identical bytes. */
bool kb_audio_synthesize(kb_audio_cue cue, uint8_t volume, int16_t *samples,
                         size_t capacity, size_t *written);
/* Writes a canonical 48 kHz, mono, PCM16 RIFF/WAVE file. */
bool kb_audio_write_wav(const char *path, kb_audio_cue cue, uint8_t volume);

/* Deterministic gameplay-to-audio mapping. Impulse uses an arbitrary
 * milliscale shared by both render backends; pan is clamped to [-1000,1000]. */
kb_audio_cue kb_audio_impact_cue(kb_audio_impact_family family,
                                 uint32_t impulse_milli);
uint16_t kb_audio_impulse_gain(uint32_t impulse_milli);
int16_t kb_audio_world_pan(int32_t world_x_milli,int32_t half_width_milli);
void kb_audio_frame_reset(kb_audio_frame *frame);
bool kb_audio_frame_add_impact(kb_audio_frame *frame,
                               kb_audio_impact_family family,
                               uint32_t impulse_milli,int32_t world_x_milli,
                               int32_t half_width_milli);
bool kb_audio_frame_add_cue(kb_audio_frame *frame,kb_audio_cue cue,
                            uint16_t gain_milli,int16_t pan_milli);

#endif
