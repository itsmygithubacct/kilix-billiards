#ifndef KB_SCREENSHOT_H
#define KB_SCREENSHOT_H

#include "kb_content.h"

#include <stdbool.h>

/* Space-separated list of scripted scene names. */
const char *kb_screenshot_scene_names(void);
/* Renders a scripted game screen to a PNG; 0 on success, 2 for bad input
 * or an unavailable renderer. */
int kb_screenshot_run(const char *path, const char *scene_id, unsigned width, unsigned height, bool gl,
                      const kb_runtime_content *content);

#endif
