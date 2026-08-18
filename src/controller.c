#include "kb_controller.h"
#include "kb_ui.h"

#include <math.h>

static bool accepts_shot(const kb_controller *controller, const kb_match *match) {
    return controller && match && !controller->help && !controller->settings &&
           (match->phase == KB_PHASE_BREAK_AIM || match->phase == KB_PHASE_AIM);
}

void kb_controller_init(kb_controller *controller) {
    if (controller) *controller = (kb_controller){0};
}

void kb_controller_cancel_charge(kb_controller *controller) {
    if (controller) controller->charging = false;
}

void kb_controller_focus_lost(kb_controller *controller, kb_match *match) {
    kb_controller_cancel_charge(controller);
    if(controller)controller->aim_fine=false;
    if (match && match->phase != KB_PHASE_PAUSED)
        (void)kb_match_pause(match);
}
void kb_controller_set_aim_fine(kb_controller*c,bool pressed){if(c)c->aim_fine=pressed;}
double kb_controller_aim_delta(const kb_controller*c,bool left){double step=c&&c->aim_fine?.001:.01;return left?step:-step;}
bool kb_controller_adjust_elevation(const kb_controller*c,double*e,bool up){double next;if(!c||!e||!isfinite(*e)||c->help||c->settings)return false;next=*e+(up?.025:-.025);if(next<0)next=0;if(next>.35)next=.35;if(next==*e)return false;*e=next;return true;}

bool kb_controller_toggle_help(kb_controller *controller) {
    if (!controller) return false;
    controller->help = !controller->help;
    controller->settings = false;
    controller->charging = false;
    return controller->help;
}

bool kb_controller_toggle_settings(kb_controller *controller) {
    if (!controller) return false;
    controller->settings = !controller->settings;
    controller->help = false;
    controller->charging = false;
    return controller->settings;
}

bool kb_controller_settings_input(kb_controller*c,kb_settings*s,int vertical,int horizontal,bool activate)
{
    if (!c || !s || !c->settings) return false;
    if (vertical < 0) c->setting_row = (c->setting_row + 6u) % 7u;
    else if (vertical > 0) c->setting_row = (c->setting_row + 1u) % 7u;
    if (horizontal || activate)
        return kb_ui_settings_adjust(s,c->setting_row,horizontal ? horizontal : 1);
    return false;
}

bool kb_controller_toggle_pause(kb_controller *controller, kb_match *match) {
    bool changed;
    if (!controller || !match || controller->help || controller->settings) return false;
    if (match->phase == KB_PHASE_PAUSED) changed = kb_match_resume(match);
    else changed = kb_match_pause(match);
    if (changed) controller->charging = false;
    return changed;
}

kb_controller_result kb_controller_space(kb_controller *controller,
                                         const kb_match *match, bool pressed) {
    if (!controller || !match) return KB_CONTROLLER_IGNORED;
    if (pressed) {
        if (!accepts_shot(controller, match)) return KB_CONTROLLER_IGNORED;
        controller->charging = true;
        return KB_CONTROLLER_HANDLED;
    }
    if (!controller->charging) return KB_CONTROLLER_IGNORED;
    controller->charging = false;
    return accepts_shot(controller, match) ? KB_CONTROLLER_FIRE : KB_CONTROLLER_HANDLED;
}

kb_controller_result kb_controller_enter(kb_controller *controller,
                                         const kb_match *match) {
    if (!accepts_shot(controller, match)) return KB_CONTROLLER_IGNORED;
    controller->charging = false;
    return KB_CONTROLLER_FIRE;
}

void kb_controller_step(kb_controller *controller, const kb_match *match,
                        double increment, double *power) {
    if (!controller || !power || !isfinite(increment) || increment <= 0.0 ||
        !isfinite(*power)) return;
    if (!controller->charging || !accepts_shot(controller, match)) return;
    *power += increment;
    if (*power > 1.0) *power = 1.0;
}
