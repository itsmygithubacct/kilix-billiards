#ifndef KB_UI_H
#define KB_UI_H

#include <stdbool.h>
#include <stdint.h>
#include "kb_match.h"
#include "kb_notice.h"
#include "kb_persist.h"

#define KB_UI_HELP_WIDTH 512u
#define KB_UI_HELP_HEIGHT 512u
#define KB_UI_HUD_WIDTH 512u
#define KB_UI_HUD_HEIGHT 128u
#define KB_UI_SETTINGS_WIDTH 512u
#define KB_UI_SETTINGS_HEIGHT 384u

typedef struct kb_ui_hud_model {
    uint8_t current_player;
    kb_group group[2];
    uint8_t remaining[2];
    uint8_t called_pocket;
    kb_foul foul;
    uint8_t winner;
    int8_t spin_x,spin_y;
    uint8_t power_percent;
    uint8_t elevation_percent;
    bool practice,ball_in_hand,paused,game_over;
    kb_notice notice;
} kb_ui_hud_model;

bool kb_ui_hud_from_match(kb_ui_hud_model *out,const kb_match *match,
                          bool practice,double power,double spin_x,double spin_y,double elevation,
                          uint8_t called_pocket,bool ball_in_hand,bool paused);
void kb_ui_hud_set_notice(kb_ui_hud_model *model,const kb_notice *notice);
bool kb_ui_hud_rgba(const kb_ui_hud_model *model,uint32_t *pixels,
                    uint32_t width,uint32_t height);

typedef enum kb_ui_command {
    KB_UI_COMMAND_NONE=0,
    KB_UI_COMMAND_QUIT,
    KB_UI_COMMAND_TOGGLE_PAUSE,
    KB_UI_COMMAND_TOGGLE_HELP,
    KB_UI_COMMAND_TOGGLE_SETTINGS
} kb_ui_command;

kb_ui_command kb_ui_command_from_key(uint32_t key);
double kb_ui_aim_step(bool left);

/* Backend-neutral, opaque RGBA help card used by the native GL backend. */
bool kb_ui_help_rgba(uint32_t *pixels,uint32_t width,uint32_t height);
bool kb_ui_settings_rgba(const kb_settings *settings,unsigned selected,
                         uint32_t *pixels,uint32_t width,uint32_t height);
bool kb_ui_settings_adjust(kb_settings *settings,unsigned selected,int direction);

#endif
