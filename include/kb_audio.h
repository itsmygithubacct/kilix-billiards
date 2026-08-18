#ifndef KB_AUDIO_H
#define KB_AUDIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KB_AUDIO_SAMPLE_RATE 48000u
#define KB_AUDIO_MAX_SAMPLES 48000u

typedef enum kb_audio_cue {
    KB_AUDIO_CUE_BREAK = 0,
    KB_AUDIO_CUE_BALL_CONTACT,
    KB_AUDIO_CUE_CUSHION,
    KB_AUDIO_CUE_POCKET,
    KB_AUDIO_CUE_FOUL,
    KB_AUDIO_CUE_WIN,
    KB_AUDIO_CUE_COUNT
} kb_audio_cue;

const char *kb_audio_cue_name(kb_audio_cue cue);
size_t kb_audio_cue_samples(kb_audio_cue cue);
/* Synthesizes signed 16-bit mono PCM. Identical inputs produce identical bytes. */
bool kb_audio_synthesize(kb_audio_cue cue, uint8_t volume, int16_t *samples,
                         size_t capacity, size_t *written);
/* Writes a canonical 48 kHz, mono, PCM16 RIFF/WAVE file. */
bool kb_audio_write_wav(const char *path, kb_audio_cue cue, uint8_t volume);

#endif
