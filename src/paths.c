#include "kb_paths.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef KB_DATA_DIR
#define KB_DATA_DIR "/usr/local/share/kilix-billiards"
#endif

static bool relative_path_valid(const char *path) {
    const char *part;
    if (!path || path[0] == '\0' || path[0] == '/') return false;
    for (part = path; *part != '\0';) {
        const char *end = strchr(part, '/');
        const size_t length = end ? (size_t)(end - part) : strlen(part);
        if (length == 0u || (length == 1u && part[0] == '.') ||
            (length == 2u && part[0] == '.' && part[1] == '.')) return false;
        if (!end) break;
        part = end + 1;
    }
    return true;
}

bool kb_data_path(const char *relative, char *path, size_t capacity) {
    char root[4096];
    int length;
    if (!relative_path_valid(relative) || !path || capacity == 0u) return false;
    if (!kb_data_root(root,sizeof(root))) return false;
    length = snprintf(path, capacity, "%s/%s", root, relative);
    return length >= 0 && (size_t)length < capacity;
}

static bool has_content(const char *root) {
    char marker[4096];
    const int length = snprintf(marker, sizeof(marker), "%s/content/rules-8ball-v1.json", root);
    return length > 0 && (size_t)length < sizeof(marker) && access(marker, R_OK) == 0;
}

static bool copy_root(const char *root, char *path, size_t capacity) {
    const int length = snprintf(path, capacity, "%s", root);
    return root[0] != '\0' && length >= 0 && (size_t)length < capacity;
}

bool kb_data_root_near(const char *executable, char *path, size_t capacity) {
    char directory[4096], candidate[4096];
    int level;
    if (!executable || executable[0] != '/' || !path || capacity == 0u) return false;
    if (snprintf(directory, sizeof(directory), "%s", executable) >= (int)sizeof(directory)) return false;
    /* bin/kilix-billiards in a checkout, bin/<variant>/kilix-billiards, or an
     * install tree whose data sits in ../share/kilix-billiards. */
    for (level = 0; level < 3; ++level) {
        char *slash = strrchr(directory, '/');
        if (!slash || slash == directory) return false;
        *slash = '\0';
        if (has_content(directory)) return copy_root(directory, path, capacity);
        if (snprintf(candidate, sizeof(candidate), "%s/share/kilix-billiards", directory) <
                (int)sizeof(candidate) && has_content(candidate))
            return copy_root(candidate, path, capacity);
    }
    return false;
}

bool kb_data_root(char *path,size_t capacity) {
    const char *root = getenv("KILIX_BILLIARDS_DATA_DIR");
    char executable[4096];
    ssize_t length;
    if (!path || capacity == 0u) return false;
    if (root && root[0] != '\0') return copy_root(root, path, capacity);
    /* A build run from anywhere (a launcher changes into bin/ first) finds the
     * content that sits beside it before falling back to the install path. */
    length = readlink("/proc/self/exe", executable, sizeof(executable) - 1u);
    if (length > 0) {
        executable[length] = '\0';
        if (kb_data_root_near(executable, path, capacity)) return true;
    }
    if (has_content(".")) return copy_root(".", path, capacity);
    return copy_root(KB_DATA_DIR, path, capacity);
}
