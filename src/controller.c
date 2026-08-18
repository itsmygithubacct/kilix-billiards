#include "kb_controller.h"

#include <math.h>

static bool accepts_shot(const kb_controller *controller, const kb_match *match) {
    return controller && match && !controller->help &&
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
    if (match && match->phase != KB_PHASE_PAUSED)
        (void)kb_match_pause(match);
}

bool kb_controller_toggle_help(kb_controller *controller) {
    if (!controller) return false;
    controller->help = !controller->help;
    controller->charging = false;
    return controller->help;
}

bool kb_controller_toggle_pause(kb_controller *controller, kb_match *match) {
    bool changed;
    if (!controller || !match || controller->help) return false;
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
