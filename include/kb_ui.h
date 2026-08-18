#ifndef KB_UI_H
#define KB_UI_H

#include <stdbool.h>
#include <stdint.h>

#define KB_UI_HELP_WIDTH 512u
#define KB_UI_HELP_HEIGHT 512u

typedef enum kb_ui_command {
    KB_UI_COMMAND_NONE=0,
    KB_UI_COMMAND_QUIT,
    KB_UI_COMMAND_TOGGLE_PAUSE,
    KB_UI_COMMAND_TOGGLE_HELP
} kb_ui_command;

kb_ui_command kb_ui_command_from_key(uint32_t key);

/* Backend-neutral, opaque RGBA help card used by the native GL backend. */
bool kb_ui_help_rgba(uint32_t *pixels,uint32_t width,uint32_t height);

#endif
