#include "kb_app.h"

#include "kb_game.h"
#include "kb_match.h"
#include "kb_physics.h"
#include "kb_render.h"

#include <inttypes.h>
#include <math.h>
#include <stdio.h>

#define KB_PI 3.14159265358979323846

static uint64_t random_next(uint64_t *state) {
    uint64_t x=*state;
    if(x==0) x=UINT64_C(0x9e3779b97f4a7c15);
    x^=x>>12; x^=x<<25; x^=x>>27; *state=x;
    return x*UINT64_C(2685821657736338717);
}

static void rack_world(kb_physics_world *world, uint64_t seed) {
    uint8_t order[15]; unsigned row, column, slot=0;
    double r=world->profile.ball_radius;
    double dx=sqrt(3.0)*r+0.0002;
    double dy=2.0*r+0.0002;
    kb_rack_order(seed,order);
    kb_physics_ball_set(world,0,(kb_vec3){0,-0.64,r});
    for(row=0;row<5;++row) for(column=0;column<=row;++column) {
        double x=((double)column-(double)row*0.5)*dy;
        double y=0.48+(double)row*dx;
        kb_physics_ball_set(world,order[slot++],(kb_vec3){x,y,r});
    }
}

bool kb_game_begin(kb_physics_world *world, kb_match *match, uint64_t seed) {
    kb_physics_profile profile=kb_physics_default_profile();
    kb_physics_world_init(world,&profile); rack_world(world,seed);
    kb_match_init(match,seed);
    return kb_match_transition(match,KB_PHASE_BREAK_AIM);
}

bool kb_game_apply_shot(kb_physics_world *world, kb_match *match,
                        const kb_shot_command_v1 *command) {
    return kb_game_apply_called_shot(world,match,command,UINT8_MAX);
}

bool kb_game_apply_called_shot(kb_physics_world *world, kb_match *match,
                               const kb_shot_command_v1 *command,
                               uint8_t called_pocket) {
    double angle=(double)command->aim_turns*(2.0*KB_PI/65536.0);
    double speed=(double)command->power*(4.8/65535.0);
    double side=(double)command->tip_x/32767.0;
    double follow=(double)command->tip_y/32767.0;
    kb_ball *cue=&world->balls[0];
    if(!cue->active || cue->pocketed || !kb_shot_command_valid(command,12000) ||
       !kb_match_begin_shot(match,called_pocket)) return false;
    cue->linear_velocity=(kb_vec3){cos(angle)*speed,sin(angle)*speed,0};
    cue->angular_velocity=(kb_vec3){-sin(angle)*speed/world->profile.ball_radius+
        cos(angle)*follow*55.0, cos(angle)*speed/world->profile.ball_radius+
        sin(angle)*follow*55.0, side*70.0};
    cue->sleep_ticks=0;
    return true;
}

bool kb_game_forward_events(kb_physics_world *world,kb_match *match) {
    uint32_t i;
    if(world->exhausted) match->journal.solver_exhausted=true;
    for(i=0;i<world->event_count;++i) {
        const kb_physics_event *source=&world->events[i]; kb_journal_event event={0};
        if(source->kind==KB_EVENT_EXHAUSTED) continue;
        event.tick=(uint32_t)(world->tick>UINT32_MAX?UINT32_MAX:world->tick);
        event.subtick=(uint16_t)fmin(65535.0,fmax(0.0,
            source->substep_time/KB_PHYSICS_DT*65535.0));
        event.ball_a=source->ball_a; event.ball_b_or_static=source->ball_b;
        event.kind=source->kind==KB_EVENT_BALL_BALL?KB_JOURNAL_EVENT_BALL_CONTACT:
                   source->kind==KB_EVENT_CUSHION?KB_JOURNAL_EVENT_CUSHION:
                   KB_JOURNAL_EVENT_POCKET;
        if(!kb_match_record_event(match,event)) return false;
    }
    return true;
}

bool kb_game_simulate_until_sleep(kb_physics_world *world,kb_match *match,
                                  uint32_t max_ticks) {
    uint32_t tick;
    for(tick=0;tick<max_ticks;++tick) {
        if(!kb_physics_step(world)||!kb_game_forward_events(world,match)) return false;
        if(kb_physics_all_sleeping(world)) return kb_match_finish_shot(match);
    }
    return false;
}

static int run_selftest(uint64_t seed,uint32_t shots) {
    kb_physics_world world; kb_match match; uint32_t shot;
    uint64_t rng=seed, combined=UINT64_C(1469598103934665603);
    for(shot=0;shot<shots;++shot) {
        kb_shot_command_v1 command;uint64_t rack_seed=random_next(&rng);
        if(!kb_game_begin(&world,&match,rack_seed)) {
            fprintf(stderr,"selftest shot=%" PRIu32 " rack=%" PRIu64 " begin failed\n",shot,rack_seed);return 1;
        }
        command=(kb_shot_command_v1){.aim_turns=(uint16_t)random_next(&rng),
            .power=(uint16_t)(18000u+(random_next(&rng)%42000u)),
            .tip_x=(int16_t)((int)(random_next(&rng)%20001u)-10000),
            .tip_y=(int16_t)((int)(random_next(&rng)%20001u)-10000),.elevation=0};
        if(!kb_game_apply_shot(&world,&match,&command)){
            fprintf(stderr,"selftest shot=%" PRIu32 " rack=%" PRIu64 " apply failed\n",shot,rack_seed);return 1;}
        if(!kb_game_simulate_until_sleep(&world,&match,KB_PHYSICS_HZ*30u)){
            unsigned ball_index;
            fprintf(stderr,"selftest shot=%" PRIu32 " rack=%" PRIu64 " aim=%u power=%u tip=%d,%d simulation failed tick=%" PRIu64 " exhausted=%u\n",shot,rack_seed,command.aim_turns,command.power,command.tip_x,command.tip_y,world.tick,world.exhausted?1u:0u);
            for(ball_index=0;ball_index<KB_MAX_BALLS;++ball_index){const kb_ball*b=&world.balls[ball_index];
                if(b->active)fprintf(stderr," ball=%u pos=%.9g,%.9g vel=%.9g,%.9g omega=%.9g,%.9g,%.9g sleep=%u\n",ball_index,b->position.x,b->position.y,b->linear_velocity.x,b->linear_velocity.y,b->angular_velocity.x,b->angular_velocity.y,b->angular_velocity.z,b->sleep_ticks);}
            return 1;}
        if(!kb_physics_world_valid(&world)){
            fprintf(stderr,"selftest shot=%" PRIu32 " rack=%" PRIu64 " invalid world\n",shot,rack_seed);return 1;}
        combined^=kb_physics_hash(&world); combined*=UINT64_C(1099511628211);
        combined^=kb_match_hash(&match); combined*=UINT64_C(1099511628211);
    }
    printf("selftest seed=%" PRIu64 " shots=%" PRIu32 " hash=%016" PRIx64 "\n",
           seed,shots,combined);
    return 0;
}

static int render_test(const char *path) {
    kb_physics_world world; kb_match match;
    if(!kb_game_begin(&world,&match,UINT64_C(1337)) ||
       !kb_render_table_ppm(&world,path,640,400)) return 1;
    printf("wrote %s hash=%016" PRIx64 "\n",path,kb_physics_hash(&world));
    return 0;
}

int kb_app_run(const kb_options *options) {
    if(options==NULL) return 2;
    switch(options->mode) {
    case KB_RUN_SELFTEST: return run_selftest(options->seed,options->shots);
    case KB_RUN_RENDER_TEST: return render_test(options->output_path);
    case KB_RUN_RULES_TEST: return run_selftest(UINT64_C(8),8);
    case KB_RUN_INTERACTIVE:
        if(options->backend==KB_BACKEND_OPENGL)return kb_gpu_run(options->practice);
        if(options->backend==KB_BACKEND_AUTO&&kb_gpu_available()){
            int result=kb_gpu_run(options->practice);
            if(result!=2)return result;
        }
        return kb_terminal_run(options->practice);
    }
    return 2;
}
