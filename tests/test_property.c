#include "kb_game.h"
#include "kb_physics_test.h"

#include <assert.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>

enum { COMMAND_COUNT=10000, MAX_TICKS=KB_PHYSICS_HZ*30 };

static uint64_t next_u64(uint64_t *state)
{
    uint64_t x=*state;
    x^=x>>12;x^=x<<25;x^=x>>27;*state=x;
    return x*UINT64_C(2685821657736338717);
}

static kb_shot_command_v1 command(uint64_t *state)
{
    kb_shot_command_v1 value={0};
    value.aim_turns=(uint16_t)next_u64(state);
    value.power=(uint16_t)(12000u+next_u64(state)%48001u);
    value.tip_x=(int16_t)((int)(next_u64(state)%20001u)-10000);
    value.tip_y=(int16_t)((int)(next_u64(state)%20001u)-10000);
    value.elevation=(uint16_t)(next_u64(state)%6001u);
    assert(kb_shot_command_valid(&value,12000));
    return value;
}

int main(void)
{
    uint64_t rng=UINT64_C(0x6b696c69782d3032),combined=UINT64_C(1469598103934665603);
    uint32_t shot;
    for(shot=0;shot<COMMAND_COUNT;++shot) {
        kb_physics_world left,right;kb_match left_match,right_match;
        const uint64_t rack_seed=next_u64(&rng);const kb_shot_command_v1 shot_command=command(&rng);
        uint32_t tick;
        assert(kb_game_begin(&left,&left_match,rack_seed));
        assert(kb_game_begin(&right,&right_match,rack_seed));
        assert(kb_game_apply_shot(&left,&left_match,&shot_command));
        assert(kb_game_apply_shot(&right,&right_match,&shot_command));
        for(tick=0;tick<MAX_TICKS;++tick) {
            const double before_left=kb_physics_kinetic_energy(&left);
            const double before_right=kb_physics_kinetic_energy(&right);
            assert(isfinite(before_left)&&isfinite(before_right));
            if(!kb_physics_step(&left)||!kb_game_forward_events(&left,&left_match)||
               !kb_physics_step_reverse_candidates(&right)||!kb_game_forward_events(&right,&right_match)) {
                fprintf(stderr,"authority failure shot=%u rack=%" PRIu64 " tick=%u command=%u,%u,%d,%d,%u exhausted=%u,%u valid=%u,%u overlap=%u,%u journal=%u,%u\n",
                        shot,rack_seed,tick,shot_command.aim_turns,shot_command.power,
                        shot_command.tip_x,shot_command.tip_y,shot_command.elevation,
                        left.exhausted?1u:0u,right.exhausted?1u:0u,
                        kb_physics_world_valid(&left)?1u:0u,kb_physics_world_valid(&right)?1u:0u,
                        kb_physics_world_nonoverlapping(&left,left.profile.collision_slop*1.01+left.profile.toi_epsilon)?1u:0u,
                        kb_physics_world_nonoverlapping(&right,right.profile.collision_slop*1.01+right.profile.toi_epsilon)?1u:0u,
                        left_match.journal.event_count,right_match.journal.event_count);
                for(uint32_t event=0;event<left.event_count;++event)
                    fprintf(stderr," event kind=%u balls=%u,%u impulse=%.17g\n",
                            (unsigned)left.events[event].kind,left.events[event].ball_a,
                            left.events[event].ball_b,left.events[event].impulse);
                return 1;
            }
            assert(!left.exhausted&&!right.exhausted);
            assert(kb_physics_world_valid(&left)&&kb_physics_world_valid(&right));
            assert(kb_physics_world_nonoverlapping(&left,
                   left.profile.collision_slop*1.01+left.profile.toi_epsilon));
            assert(kb_physics_world_nonoverlapping(&right,
                   right.profile.collision_slop*1.01+right.profile.toi_epsilon));
            /* Contacts and cloth are dissipative. Permit only rounding-scale drift. */
            if(kb_physics_kinetic_energy(&left)>before_left+1e-8||
               kb_physics_kinetic_energy(&right)>before_right+1e-8) {
                fprintf(stderr,"energy increase shot=%u rack=%" PRIu64 " tick=%u before=%.17g after=%.17g\n",
                        shot,rack_seed,tick,before_left,kb_physics_kinetic_energy(&left));
                for(uint32_t event=0;event<left.event_count;++event)
                    fprintf(stderr," event kind=%u balls=%u,%u impulse=%.17g\n",
                            (unsigned)left.events[event].kind,left.events[event].ball_a,
                            left.events[event].ball_b,left.events[event].impulse);
                return 1;
            }
            if(kb_physics_all_sleeping(&left)&&kb_physics_all_sleeping(&right))break;
        }
        assert(tick<MAX_TICKS);
        assert(kb_match_finish_shot(&left_match));
        assert(kb_match_finish_shot(&right_match));
        assert(kb_game_authority_hash(&left,&left_match)==
               kb_game_authority_hash(&right,&right_match));
        combined^=kb_game_authority_hash(&left,&left_match);
        combined*=UINT64_C(1099511628211);
    }
    printf("property commands=%u hash=%016" PRIx64 " status=ok\n",COMMAND_COUNT,combined);
    return 0;
}
