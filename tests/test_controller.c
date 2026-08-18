#include "kb_controller.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

static void ready(kb_match *match) {
    kb_match_init(match, 1);
    assert(kb_match_transition(match, KB_PHASE_BREAK_AIM));
}

int main(void) {
    kb_controller terminal, gpu;
    kb_match tm, gm;
    double tp = .25, gp = .25;
    ready(&tm); ready(&gm);
    kb_controller_init(&terminal); kb_controller_init(&gpu);

    assert(kb_controller_space(&terminal, &tm, true) == KB_CONTROLLER_HANDLED);
    assert(kb_controller_space(&gpu, &gm, true) == KB_CONTROLLER_HANDLED);
    kb_controller_step(&terminal, &tm, .2, &tp);
    kb_controller_step(&gpu, &gm, .2, &gp);
    assert(tp == gp && tp == .45);
    kb_controller_step(&terminal, &tm, NAN, &tp);
    assert(tp == .45);
    assert(kb_controller_space(&terminal, &tm, false) == KB_CONTROLLER_FIRE);
    assert(kb_controller_space(&gpu, &gm, false) == KB_CONTROLLER_FIRE);
    assert(!terminal.charging && !gpu.charging);

    assert(kb_controller_enter(&terminal, &tm) == KB_CONTROLLER_FIRE);
    assert(kb_controller_enter(&gpu, &gm) == KB_CONTROLLER_FIRE);
    assert(kb_controller_space(&terminal, &tm, true) == KB_CONTROLLER_HANDLED);
    assert(kb_controller_space(&gpu, &gm, true) == KB_CONTROLLER_HANDLED);
    kb_controller_focus_lost(&terminal, &tm); kb_controller_focus_lost(&gpu, &gm);
    assert(tm.phase == KB_PHASE_PAUSED && gm.phase == KB_PHASE_PAUSED);
    assert(kb_controller_space(&terminal, &tm, false) == KB_CONTROLLER_IGNORED);
    assert(kb_controller_space(&gpu, &gm, false) == KB_CONTROLLER_IGNORED);
    assert(kb_controller_toggle_pause(&terminal, &tm));
    assert(kb_controller_toggle_pause(&gpu, &gm));

    assert(kb_controller_space(&terminal, &tm, true) == KB_CONTROLLER_HANDLED);
    assert(kb_controller_space(&gpu, &gm, true) == KB_CONTROLLER_HANDLED);
    assert(kb_controller_toggle_help(&terminal));
    assert(kb_controller_toggle_help(&gpu));
    assert(!terminal.charging && !gpu.charging);
    assert(kb_controller_enter(&terminal, &tm) == KB_CONTROLLER_IGNORED);
    assert(kb_controller_enter(&gpu, &gm) == KB_CONTROLLER_IGNORED);
    assert(!kb_controller_toggle_help(&terminal));
    assert(!kb_controller_toggle_help(&gpu));

    assert(kb_controller_toggle_pause(&terminal, &tm));
    assert(kb_controller_toggle_pause(&gpu, &gm));
    assert(tm.phase == KB_PHASE_PAUSED && gm.phase == KB_PHASE_PAUSED);
    assert(kb_controller_enter(&terminal, &tm) == KB_CONTROLLER_IGNORED);
    assert(kb_controller_enter(&gpu, &gm) == KB_CONTROLLER_IGNORED);
    assert(kb_controller_toggle_pause(&terminal, &tm));
    assert(kb_controller_toggle_pause(&gpu, &gm));
    assert(tm.phase == KB_PHASE_BREAK_AIM && gm.phase == KB_PHASE_BREAK_AIM);
    {kb_settings a,b;kb_settings_default(&a);b=a;assert(kb_controller_toggle_settings(&terminal));assert(kb_controller_toggle_settings(&gpu));assert(kb_controller_settings_input(&terminal,&a,0,-1,false));assert(kb_controller_settings_input(&gpu,&b,0,-1,false));assert(a.master_volume==b.master_volume);assert(!kb_controller_toggle_settings(&terminal));assert(!kb_controller_toggle_settings(&gpu));}
    {double elevation=0;assert(kb_controller_aim_delta(&terminal,true)==.01);kb_controller_set_aim_fine(&terminal,true);assert(kb_controller_aim_delta(&terminal,true)==.001);assert(kb_controller_adjust_elevation(&terminal,&elevation,true)&&elevation==.025);kb_controller_focus_lost(&terminal,&tm);assert(!terminal.aim_fine);}

    puts("controller tests passed");
    return 0;
}
