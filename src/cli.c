#include "kb_app.h"

#include <errno.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

static bool parse_u64(const char *text, uint64_t *value) {
    char *end = NULL;
    uintmax_t parsed;
    if (text == NULL || *text == '\0' || *text == '-') return false;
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

bool kb_parse_options(int argc, char **argv, kb_options *options) {
    if (options == NULL || argv == NULL || argc < 1) return false;
    *options = (kb_options){.mode = KB_RUN_INTERACTIVE,
                            .seed = UINT64_C(1337), .shots = 100};
    if (argc == 1) return true;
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
    if (argc == 3 && strcmp(argv[1], "--render-test") == 0 &&
        argv[2][0] != '\0') {
        options->mode = KB_RUN_RENDER_TEST;
        options->output_path = argv[2];
        return true;
    }
    return false;
}
