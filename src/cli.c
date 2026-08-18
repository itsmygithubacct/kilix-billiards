#include "kb_app.h"

#include <errno.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

static bool parse_u64(const char *text, uint64_t *value) {
    char *end = NULL;
    uintmax_t parsed;
    if (text == NULL || *text == '\0' || *text == '-' || *text == '+') return false;
    errno = 0;
    parsed = strtoumax(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' || parsed > UINT64_MAX)
        return false;
    *value = (uint64_t)parsed;
    return true;
}

static bool parse_u32(const char *text, uint32_t *value) {
    uint64_t parsed;
    if (!parse_u64(text, &parsed) || parsed == 0 || parsed > UINT32_C(1000000))
        return false;
    *value = (uint32_t)parsed;
    return true;
}

static bool parse_options(int argc, char **argv, kb_options *options) {
    int i;
    if (options == NULL || argv == NULL || argc < 1) return false;
    *options = (kb_options){.mode = KB_RUN_INTERACTIVE,
                            .seed = UINT64_C(1337), .shots = 100,
                            .backend = KB_BACKEND_AUTO};
    for (i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--practice") == 0) { options->practice = true; continue; }
        if (strcmp(argv[i], "--match") == 0) { options->practice = false; continue; }
        if (strcmp(argv[i], "--backend") == 0 && i + 1 < argc &&
            kb_backend_parse(argv[i + 1], &options->backend)) { ++i; continue; }
        if (strncmp(argv[i], "--renderer=", 11u) == 0 &&
            kb_backend_parse(argv[i] + 11, &options->backend)) continue;
        break;
    }
    if (i == argc) return true;
    if (i != 1) return false;
    if (argc == 2 && strcmp(argv[1], "--rules-test") == 0) {
        options->mode = KB_RUN_RULES_TEST;
        return true;
    }
    if (argc == 4 && strcmp(argv[1], "--selftest") == 0 &&
        parse_u64(argv[2], &options->seed) &&
        parse_u32(argv[3], &options->shots)) {
        options->mode = KB_RUN_SELFTEST;
        return true;
    }
    if (argc == 5 && strcmp(argv[1], "--render-test") == 0 &&
        argv[2][0] != '\0' && argv[3][0] != '\0' &&
        strcmp(argv[4],"--renderer=scalar")==0) {
        options->mode = KB_RUN_RENDER_TEST;
        options->output_path = argv[2];
        options->scene_id = argv[3];
        options->backend = KB_BACKEND_SCALAR;
        return true;
    }
    if(argc==3&&strcmp(argv[1],"--physics-profile")==0&&argv[2][0]){options->mode=KB_RUN_PROFILE_CHECK;options->input_path=argv[2];return true;}
    if(argc==4&&strcmp(argv[1],"--simulate-shot")==0&&argv[2][0]&&argv[3][0]){options->mode=KB_RUN_SIMULATE_SHOT;options->input_path=argv[2];options->command_text=argv[3];return true;}
    if(argc==3&&strcmp(argv[1],"--verify-replay")==0&&argv[2][0]){options->mode=KB_RUN_VERIFY_REPLAY;options->input_path=argv[2];return true;}
    if(argc==2&&strcmp(argv[1],"--asset-check")==0){options->mode=KB_RUN_ASSET_CHECK;return true;}
    return false;
}

bool kb_parse_options(int argc, char **argv, kb_options *options) {
    kb_options parsed;
    if (options == NULL || !parse_options(argc, argv, &parsed)) return false;
    *options = parsed;
    return true;
}
