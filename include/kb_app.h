#ifndef KB_APP_H
#define KB_APP_H

#include <stdbool.h>
#include <stdint.h>

#include "kb_gpu.h"

#define KB_VERSION "0.1.0-dev"

typedef enum kb_run_mode {
    KB_RUN_INTERACTIVE = 0,
    KB_RUN_SELFTEST,
    KB_RUN_RENDER_TEST,
    KB_RUN_RULES_TEST
} kb_run_mode;

typedef struct kb_options {
    kb_run_mode mode;
    uint64_t seed;
    uint32_t shots;
    const char *output_path;
    bool practice;
    kb_backend backend;
} kb_options;

bool kb_parse_options(int argc, char **argv, kb_options *options);
int kb_app_run(const kb_options *options);

#endif
