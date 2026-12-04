#include "kb_app.h"

#include <stdio.h>
#include <string.h>

static void usage(FILE *stream) {
    fputs("usage: kilix-billiards [OPTIONS]\n"
          "\n"
          "Play:\n"
          "  (no options)              open the title screen\n"
          "  --match                   continue the saved game, or start 8-ball\n"
          "  --practice                start practice\n"
          "  --game 8ball|9ball        start a game of this type\n"
          "  --opponent cpu|human      against the computer or a friend\n"
          "  --difficulty rookie|amateur|pro|master\n"
          "                            computer skill level\n"
          "  --renderer=auto|gl|scalar native GPU window, or the terminal\n"
          "                            (--backend auto|gl|scalar also works)\n"
          "\n"
          "Other:\n"
          "  --help, --version\n"
          "  --screenshot OUT.png SCENE [W H] [--renderer=gl|scalar]\n"
          "                            render a game screen to a PNG\n"
          "  --rules-test | --selftest SEED SHOTS | --asset-check\n"
          "  --render-test OUTPUT_DIR SCENE_ID --renderer=scalar|gl\n"
          "  --physics-profile PATH\n"
          "  --simulate-shot FIXTURE AIM,POWER,TIP_X,TIP_Y,ELEVATION\n"
          "  --verify-replay PATH\n"
          "  --export-replay OUT        copy the latest game's replay to OUT\n"
          "\n"
          "Environment: KILIX_BILLIARDS_DATA_DIR (game content), XDG_DATA_HOME (saves),\n"
          "KILIX_BILLIARDS_THREADS (terminal renderer threads).\n", stream);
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
