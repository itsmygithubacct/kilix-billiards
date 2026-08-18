#ifndef KB_PATHS_H
#define KB_PATHS_H

#include <stdbool.h>
#include <stddef.h>

/*
 * Resolve a repository-relative content path. KILIX_BILLIARDS_DATA_DIR takes
 * precedence over the compiled install location, which keeps packaged builds
 * relocatable for testing and lets distributors override the data root.
 */
bool kb_data_path(const char *relative_path, char *path, size_t capacity);
bool kb_data_root(char *path, size_t capacity);

#endif
