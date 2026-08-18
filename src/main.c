#include "kb_app.h"

#include <stdio.h>
#include <string.h>

static void usage(FILE *stream) {
    fputs("usage: kilix-billiards [--practice|--match] [--renderer=auto|gl|scalar|headless]\n"
          "       kilix-billiards [--practice|--match] [--backend auto|gl|scalar]\n"
          "       kilix-billiards [--help|--version|--rules-test|"
          "--selftest SEED SHOTS]\n"
          "       kilix-billiards --render-test OUTPUT_DIR SCENE_ID --renderer=scalar\n"
          "       kilix-billiards --physics-profile PATH\n"
          "       kilix-billiards --simulate-shot FIXTURE AIM,POWER,TIP_X,TIP_Y,ELEVATION\n"
          "       kilix-billiards --verify-replay PATH | --asset-check\n", stream);
}

int main(int argc, char **argv) {
    kb_options options;
    if (argc == 2 && strcmp(argv[1], "--help") == 0) {
        usage(stdout);
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        puts("kilix-billiards " KB_VERSION);
        return 0;
    }
    if (!kb_parse_options(argc, argv, &options)) {
        usage(stderr);
        return 2;
    }
    return kb_app_run(&options);
}
