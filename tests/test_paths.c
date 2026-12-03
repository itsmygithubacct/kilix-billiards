#include "kb_paths.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void touch_marker(const char *root) {
    char path[512];
    FILE *file;
    assert(snprintf(path, sizeof(path), "%s/content", root) < (int)sizeof(path));
    assert(mkdir(path, 0700) == 0);
    assert(snprintf(path, sizeof(path), "%s/content/rules-8ball-v1.json", root) < (int)sizeof(path));
    file = fopen(path, "w");
    assert(file != NULL);
    fclose(file);
}

static void remove_marker(const char *root) {
    char path[512];
    assert(snprintf(path, sizeof(path), "%s/content/rules-8ball-v1.json", root) < (int)sizeof(path));
    assert(unlink(path) == 0);
    assert(snprintf(path, sizeof(path), "%s/content", root) < (int)sizeof(path));
    assert(rmdir(path) == 0);
}

/* A checkout's bin/kilix-billiards and an install tree's share directory are
 * found from the executable path alone, whatever the working directory. */
static void test_executable_relative(void) {
    char top[] = "/tmp/kb-paths-XXXXXX", dir[512], exe[512], share[512], root[512];
    assert(mkdtemp(top) != NULL);
    assert(snprintf(dir, sizeof(dir), "%s/bin", top) < (int)sizeof(dir));
    assert(mkdir(dir, 0700) == 0);
    assert(snprintf(exe, sizeof(exe), "%s/bin/kilix-billiards", top) < (int)sizeof(exe));
    assert(!kb_data_root_near(exe, root, sizeof(root)));
    touch_marker(top);
    assert(kb_data_root_near(exe, root, sizeof(root)));
    assert(strcmp(root, top) == 0);
    assert(!kb_data_root_near("bin/kilix-billiards", root, sizeof(root)));
    assert(!kb_data_root_near(exe, root, 4u));
    remove_marker(top);

    assert(snprintf(share, sizeof(share), "%s/share", top) < (int)sizeof(share));
    assert(mkdir(share, 0700) == 0);
    assert(snprintf(share, sizeof(share), "%s/share/kilix-billiards", top) < (int)sizeof(share));
    assert(mkdir(share, 0700) == 0);
    touch_marker(share);
    assert(kb_data_root_near(exe, root, sizeof(root)));
    assert(strcmp(root, share) == 0);
    remove_marker(share);
    assert(rmdir(share) == 0);
    assert(snprintf(share, sizeof(share), "%s/share", top) < (int)sizeof(share));
    assert(rmdir(share) == 0);
    assert(rmdir(dir) == 0);
    assert(rmdir(top) == 0);
}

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
    test_executable_relative();
    return 0;
}
