#ifndef KB_GPU_H
#define KB_GPU_H

#include <stdbool.h>
#include <stdint.h>
#include "kb_physics.h"
#include "kb_content.h"

typedef enum kb_backend {
    KB_BACKEND_AUTO = 0,
    KB_BACKEND_OPENGL,
    KB_BACKEND_SCALAR
} kb_backend;

/* True only when the binary contains the Wayland/EGL backend and its runtime
 * prerequisites (WAYLAND_DISPLAY and an accessible display) are present. */
bool kb_gpu_available(void);
const char *kb_backend_name(kb_backend backend);
bool kb_backend_parse(const char *text, kb_backend *out);

/* Run the native Wayland/EGL game. Returns 2 when the backend is unavailable,
 * allowing AUTO callers to fall back to kb_terminal_run(). */
int kb_gpu_run(bool practice);
int kb_gpu_run_profile(bool practice,const kb_physics_profile *profile);
int kb_gpu_run_content(bool practice,const kb_runtime_content *content);
struct kb_session_options;
/* Runs the full game in a Wayland window; 2 when the backend is unavailable. */
int kb_gpu_run_session(const struct kb_session_options *options);

#endif
