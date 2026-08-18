#include "kb_audio.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    int16_t a[KB_AUDIO_MAX_SAMPLES], b[KB_AUDIO_MAX_SAMPLES];
    size_t i, na = 0, nb = 0;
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
    return 0;
}
