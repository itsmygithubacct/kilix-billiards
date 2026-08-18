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

bool kb_data_root(char *path,size_t capacity) {
    const char *root=getenv("KILIX_BILLIARDS_DATA_DIR"); int length;
    if(!path||capacity==0u)return false;
    if(!root||root[0]=='\0')root=access("assets/audio/break.wav",R_OK)==0?".":KB_DATA_DIR;
    if(root[0]=='\0')return false;
    length=snprintf(path,capacity,"%s",root);
    return length>=0&&(size_t)length<capacity;
}
