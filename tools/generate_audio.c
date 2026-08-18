#include "kb_audio.h"

#include <stdio.h>

int main(int argc, char **argv) {
    kb_audio_cue cue;
    if (argc != 2 || argv[1][0] == '\0') {
        fputs("usage: generate_audio OUTPUT_DIRECTORY\n", stderr);
        return 2;
    }
    for (cue = KB_AUDIO_CUE_BREAK; cue < KB_AUDIO_CUE_COUNT;
         cue = (kb_audio_cue)(cue + 1)) {
        char path[4096];
        const int length = snprintf(path, sizeof(path), "%s/%s.wav", argv[1],
                                    kb_audio_cue_name(cue));
        if (length < 0 || (size_t)length >= sizeof(path) ||
            !kb_audio_write_wav(path, cue, 90u)) {
            fprintf(stderr, "failed to generate %s\n", kb_audio_cue_name(cue));
            return 1;
        }
    }
    return 0;
}
