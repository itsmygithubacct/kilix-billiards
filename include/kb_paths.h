#ifndef KB_PATHS_H
#define KB_PATHS_H

#include <stdbool.h>
#include <stddef.h>

/*
 * Resolve a repository-relative content path. KILIX_BILLIARDS_DATA_DIR takes
 * precedence; then content next to the running executable (a checkout's
 * bin/.., or ../share/kilix-billiards of an install tree); then the current
 * directory; then the compiled install location.
 */
bool kb_data_path(const char *relative_path, char *path, size_t capacity);
bool kb_data_root(char *path, size_t capacity);
/* The data root found near an absolute executable path, if any. */
bool kb_data_root_near(const char *executable, char *path, size_t capacity);

#endif
