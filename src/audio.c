#include "kb_audio.h"

#include <stdio.h>
#include <stdlib.h>

static const uint32_t durations[KB_AUDIO_CUE_COUNT] = {
    7200u, 2400u, 3600u, 9600u, 12000u, 24000u
};

const char *kb_audio_cue_name(kb_audio_cue cue) {
    static const char *const names[KB_AUDIO_CUE_COUNT] = {
        "break", "ball-contact", "cushion", "pocket", "foul", "win"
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
        case KB_AUDIO_CUE_BREAK:
            sample = triangle(advance(&p1, 170u)) / 2 + ((int32_t)(noise >> 16) - 32768) / 2;
            envelope = (envelope * envelope) / 32767;
            break;
        case KB_AUDIO_CUE_BALL_CONTACT:
            sample = triangle(advance(&p1, 880u));
            envelope = (envelope * envelope) / 32767;
            break;
        case KB_AUDIO_CUE_CUSHION:
            sample = (triangle(advance(&p1, 260u)) * 3 + triangle(advance(&p2, 390u))) / 4;
            break;
        case KB_AUDIO_CUE_POCKET:
            sample = (triangle(advance(&p1, 120u)) + triangle(advance(&p2, 180u))) / 2;
            break;
        case KB_AUDIO_CUE_FOUL:
            sample = (triangle(advance(&p1, i < count / 2u ? 220u : 165u)) * 3) / 4;
            break;
        case KB_AUDIO_CUE_WIN: {
            static const uint16_t notes[] = {262u, 330u, 392u, 523u};
            size_t note = (i * 4u) / count;
            sample = (triangle(advance(&p1, notes[note])) * 3) / 4;
            envelope = 24576 + envelope / 4;
            break;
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
