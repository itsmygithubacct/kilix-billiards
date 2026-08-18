#include "kb_game.h"

#include <assert.h>
#include <stdio.h>

static void test_deterministic_break(void) {
    kb_physics_world a,b; kb_match ma,mb;
    kb_shot_command_v1 shot={.aim_turns=16384,.power=52000};
    assert(kb_game_begin(&a,&ma,1234)); assert(kb_game_begin(&b,&mb,1234));
    assert(kb_physics_hash(&a)==kb_physics_hash(&b));
    assert(kb_game_apply_shot(&a,&ma,&shot)); assert(kb_game_apply_shot(&b,&mb,&shot));
    assert(kb_game_simulate_until_sleep(&a,&ma,KB_PHYSICS_HZ*30u));
    assert(kb_game_simulate_until_sleep(&b,&mb,KB_PHYSICS_HZ*30u));
    assert(kb_physics_hash(&a)==kb_physics_hash(&b));
    assert(kb_match_hash(&ma)==kb_match_hash(&mb));
    assert(a.tick==b.tick && ma.shot_number==1);
}

static void test_invalid_shot_does_not_start(void) {
    kb_physics_world world;kb_match match;
    kb_shot_command_v1 invalid={0};
    assert(kb_game_begin(&world,&match,1));
    assert(!kb_game_apply_shot(&world,&match,&invalid));
    assert(match.phase==KB_PHASE_BREAK_AIM&&world.tick==0);
}

int main(void){test_deterministic_break();test_invalid_shot_does_not_start();
    puts("game integration tests passed");return 0;}
