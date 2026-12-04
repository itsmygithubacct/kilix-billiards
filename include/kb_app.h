#ifndef KB_APP_H
#define KB_APP_H

#include <stdbool.h>
#include <stdint.h>

#include "kb_gpu.h"

#define KB_VERSION "0.3.0"

typedef enum kb_run_mode {
    KB_RUN_INTERACTIVE = 0,
    KB_RUN_SELFTEST,
    KB_RUN_RENDER_TEST,
    KB_RUN_RULES_TEST,
    KB_RUN_PROFILE_CHECK,
    KB_RUN_SIMULATE_SHOT,
    KB_RUN_VERIFY_REPLAY,
    KB_RUN_ASSET_CHECK,
    KB_RUN_SCREENSHOT,
    KB_RUN_EXPORT_REPLAY
} kb_run_mode;

typedef struct kb_options {
    kb_run_mode mode;
    uint64_t seed;
    uint32_t shots;
    const char *output_path;
    const char *scene_id;
    const char *input_path;
    const char *command_text;
    bool practice;
    bool match;              /* --match given explicitly */
    bool backend_explicit;   /* --backend/--renderer given */
    int game;                /* -1 or kb_game_type from --game */
    int opponent;            /* -1, 0 = CPU, 1 = human */
    int difficulty;          /* -1 or kb_ai_level */
    unsigned width, height;  /* --screenshot size */
    kb_backend backend;
} kb_options;

bool kb_parse_options(int argc, char **argv, kb_options *options);
int kb_app_run(const kb_options *options);

#endif
