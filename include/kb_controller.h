#ifndef KB_CONTROLLER_H
#define KB_CONTROLLER_H

#include "kb_match.h"
#include "kb_persist.h"

#include <stdbool.h>

typedef struct kb_controller {
    bool charging;
    bool help;
    bool settings;
    unsigned setting_row;
    bool aim_fine;
} kb_controller;

typedef enum kb_controller_result {
    KB_CONTROLLER_IGNORED,
    KB_CONTROLLER_HANDLED,
    KB_CONTROLLER_FIRE
} kb_controller_result;

void kb_controller_init(kb_controller *controller);
void kb_controller_cancel_charge(kb_controller *controller);
void kb_controller_focus_lost(kb_controller *controller, kb_match *match);
bool kb_controller_toggle_help(kb_controller *controller);
bool kb_controller_toggle_settings(kb_controller *controller);
bool kb_controller_settings_input(kb_controller *controller,kb_settings *settings,
                                  int vertical,int horizontal,bool activate);
bool kb_controller_toggle_pause(kb_controller *controller, kb_match *match);
kb_controller_result kb_controller_space(kb_controller *controller,
                                         const kb_match *match, bool pressed);
kb_controller_result kb_controller_enter(kb_controller *controller,
                                         const kb_match *match);
void kb_controller_step(kb_controller *controller, const kb_match *match,
                        double increment, double *power);
void kb_controller_set_aim_fine(kb_controller *controller,bool pressed);
double kb_controller_aim_delta(const kb_controller *controller,bool left);
bool kb_controller_adjust_elevation(const kb_controller *controller,double *elevation,bool up);

#endif
