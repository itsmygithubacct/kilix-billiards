#ifndef KB_SHELL_H
#define KB_SHELL_H

/* Helpers shared by the terminal and Wayland front-ends. */

#include "kb_content.h"
#include "kb_gpu_platform.h"

#include <stdbool.h>
#include <stdint.h>

bool kb_shell_content_valid(const kb_runtime_content *content);
kb_runtime_content kb_shell_content_from_profile(const kb_physics_profile *profile);
/* Maps a Kitty keyboard-protocol key code onto a session key (0 = ignore). */
uint32_t kb_shell_key_from_terminal(uint32_t key);
/* Maps a Wayland key onto a session key (0 = ignore). */
uint32_t kb_shell_key_from_gpu(kb_gpu_key key);

#endif
