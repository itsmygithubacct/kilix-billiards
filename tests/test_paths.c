#include "kb_paths.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    char path[256];
    assert(setenv("KILIX_BILLIARDS_DATA_DIR", "/tmp/kb-data", 1) == 0);
    assert(kb_data_path("content/audio-cues.txt", path, sizeof(path)));
    assert(strcmp(path, "/tmp/kb-data/content/audio-cues.txt") == 0);
    assert(!kb_data_path("../secret", path, sizeof(path)));
    assert(!kb_data_path("content/../secret", path, sizeof(path)));
    assert(!kb_data_path("/absolute", path, sizeof(path)));
    assert(!kb_data_path("", path, sizeof(path)));
    assert(!kb_data_path("content/audio-cues.txt", path, 4u));
    return 0;
}
