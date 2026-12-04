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

static bool parse_choice(const char *text, const char *const *names, int count, int *out) {
    for (int i = 0; i < count; ++i)
        if (names[i] && strcmp(text, names[i]) == 0) { *out = i; return true; }
    return false;
}

static bool parse_game(const char *t, int *out) {
    static const char *const a[] = {"8ball", "9ball"}, *const b[] = {"8-ball", "9-ball"},
                             *const c[] = {"eight", "nine"}, *const d[] = {"8", "9"};
    return parse_choice(t, a, 2, out) || parse_choice(t, b, 2, out) || parse_choice(t, c, 2, out) ||
           parse_choice(t, d, 2, out);
}

static bool parse_opponent(const char *t, int *out) {
    static const char *const a[] = {"cpu", "human"}, *const b[] = {"computer", "friend"};
    return parse_choice(t, a, 2, out) || parse_choice(t, b, 2, out);
}

static bool parse_difficulty(const char *t, int *out) {
    static const char *const a[] = {"rookie", "amateur", "pro", "master"}, *const b[] = {"1", "2", "3", "4"};
    return parse_choice(t, a, 4, out) || parse_choice(t, b, 4, out);
}

/* Accepts "--name=value" or "--name value"; advances *i past a separate value. */
static const char *option_value(int argc, char **argv, int *i, const char *name) {
    size_t n = strlen(name);
    if (strncmp(argv[*i], name, n) != 0) return NULL;
    if (argv[*i][n] == '=') return argv[*i] + n + 1;
    if (argv[*i][n] == '\0' && *i + 1 < argc) return argv[++*i];
    return NULL;
}

static bool parse_options(int argc, char **argv, kb_options *options) {
    int i;
    if (options == NULL || argv == NULL || argc < 1) return false;
    *options = (kb_options){.mode = KB_RUN_INTERACTIVE,
                            .seed = UINT64_C(1337), .shots = 100,
                            .backend = KB_BACKEND_AUTO,
                            .game = -1, .opponent = -1, .difficulty = -1};
    for (i = 1; i < argc; ++i) {
        const char *v;
        int at = i;
        if (strcmp(argv[i], "--practice") == 0) { options->practice = true; options->match = false; continue; }
        if (strcmp(argv[i], "--match") == 0) { options->practice = false; options->match = true; continue; }
        if (strcmp(argv[i], "--backend") == 0 && i + 1 < argc &&
            kb_backend_parse(argv[i + 1], &options->backend)) { ++i; options->backend_explicit = true; continue; }
        if (strncmp(argv[i], "--renderer=", 11u) == 0 &&
            kb_backend_parse(argv[i] + 11, &options->backend)) { options->backend_explicit = true; continue; }
        if ((v = option_value(argc, argv, &i, "--game")) != NULL) {
            if (!parse_game(v, &options->game)) return false;
            continue;
        }
        if ((v = option_value(argc, argv, &i, "--opponent")) != NULL) {
            if (!parse_opponent(v, &options->opponent)) return false;
            continue;
        }
        if ((v = option_value(argc, argv, &i, "--difficulty")) != NULL) {
            if (!parse_difficulty(v, &options->difficulty)) return false;
            continue;
        }
        i = at;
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
        (strcmp(argv[4],"--renderer=scalar")==0||strcmp(argv[4],"--renderer=gl")==0)) {
        options->mode = KB_RUN_RENDER_TEST;
        options->output_path = argv[2];
        options->scene_id = argv[3];
        options->backend = strcmp(argv[4],"--renderer=gl")==0 ? KB_BACKEND_OPENGL : KB_BACKEND_SCALAR;
        return true;
    }
    if(argc==3&&strcmp(argv[1],"--physics-profile")==0&&argv[2][0]){options->mode=KB_RUN_PROFILE_CHECK;options->input_path=argv[2];return true;}
    if(argc==4&&strcmp(argv[1],"--simulate-shot")==0&&argv[2][0]&&argv[3][0]){options->mode=KB_RUN_SIMULATE_SHOT;options->input_path=argv[2];options->command_text=argv[3];return true;}
    if(argc==3&&strcmp(argv[1],"--verify-replay")==0&&argv[2][0]){options->mode=KB_RUN_VERIFY_REPLAY;options->input_path=argv[2];return true;}
    if(argc==3&&strcmp(argv[1],"--export-replay")==0&&argv[2][0]){options->mode=KB_RUN_EXPORT_REPLAY;options->output_path=argv[2];return true;}
    if(argc==2&&strcmp(argv[1],"--asset-check")==0){options->mode=KB_RUN_ASSET_CHECK;return true;}
    if(argc>=4&&strcmp(argv[1],"--screenshot")==0){
        const char *pos[4]={NULL,NULL,NULL,NULL};int npos=0;uint64_t w=1280,h=800;
        options->backend=KB_BACKEND_SCALAR;
        for(int k=2;k<argc;++k){
            if(strncmp(argv[k],"--renderer=",11u)==0){if(!kb_backend_parse(argv[k]+11,&options->backend))return false;continue;}
            if(npos==4||!argv[k][0])return false;
            pos[npos++]=argv[k];
        }
        if(npos!=2&&npos!=4)return false;
        if(npos==4&&(!parse_u64(pos[2],&w)||!parse_u64(pos[3],&h)||w<160||h<120||w>3840||h>2160))return false;
        options->mode=KB_RUN_SCREENSHOT;options->output_path=pos[0];options->scene_id=pos[1];
        options->width=(unsigned)w;options->height=(unsigned)h;return true;}
    return false;
}

bool kb_parse_options(int argc, char **argv, kb_options *options) {
    kb_options parsed;
    if (options == NULL || !parse_options(argc, argv, &parsed)) return false;
    *options = parsed;
    return true;
}
