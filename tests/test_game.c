#include "kb_game.h"
#include "kb_gpu.h"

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

static void test_rail_mouth_cannot_leak_ball(void) {
    kb_physics_world world;kb_match match;unsigned i;
    kb_shot_command_v1 shot={.aim_turns=19859,.power=56423,.tip_x=-3518,.tip_y=-196};
    assert(kb_game_begin(&world,&match,UINT64_C(3038808208316485301)));
    assert(kb_game_apply_shot(&world,&match,&shot));
    assert(kb_game_simulate_until_sleep(&world,&match,KB_PHYSICS_HZ*30u));
    for(i=0;i<KB_MAX_BALLS;++i)if(world.balls[i].active){
        assert(world.balls[i].position.x>=-world.profile.table_half_width);
        assert(world.balls[i].position.x<= world.profile.table_half_width);
        assert(world.balls[i].position.y>=-world.profile.table_half_length);
        assert(world.balls[i].position.y<= world.profile.table_half_length);
    }
}
static void test_elevation_changes_canonical_shot(void){kb_physics_world flat,raised;kb_match fm,rm;kb_shot_command_v1 a={.aim_turns=0,.power=40000},b=a;b.elevation=12000;assert(kb_game_begin(&flat,&fm,5)&&kb_game_begin(&raised,&rm,5));assert(kb_game_apply_shot(&flat,&fm,&a)&&kb_game_apply_shot(&raised,&rm,&b));assert(raised.balls[0].linear_velocity.x<flat.balls[0].linear_velocity.x);assert(raised.balls[0].linear_velocity.x>0);}

int main(void){test_deterministic_break();test_invalid_shot_does_not_start();test_rail_mouth_cannot_leak_ball();test_elevation_changes_canonical_shot();
    assert(kb_terminal_run_content(false,NULL)==2);
    assert(kb_terminal_run_content_notice(false,NULL,KB_NOTICE_BACKEND_FALLBACK)==2);
    assert(kb_gpu_run_content(false,NULL)==2);
    puts("game integration tests passed");return 0;}
