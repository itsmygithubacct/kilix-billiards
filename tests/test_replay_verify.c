#include "kb_game.h"

#include <assert.h>
#include <string.h>

int main(void) {
    const uint64_t seed=UINT64_C(0x1020304050607080);
    const uint32_t limit=KB_PHYSICS_HZ*30u;
    kb_physics_world world,verified_world;
    kb_match match,verified_match;
    kb_replay replay,decoded,tampered;
    kb_shot_command_v1 miss={.aim_turns=0,.power=26000};
    kb_shot_command_v1 followup={.aim_turns=16384,.power=52000,.tip_x=1200,.tip_y=2400};
    uint8_t bytes[KB_REPLAY_HEADER_SIZE+2u*KB_REPLAY_RECORD_SIZE];
    size_t written=0;
    uint32_t failed=UINT32_MAX;

    assert(kb_game_begin(&world,&match,seed));
    kb_game_replay_init(&replay,seed);
    assert(kb_game_replay_record_shot(&replay,&world,&match,&miss,UINT8_MAX,limit));
    assert(replay.count==1&&replay.records[0].resolution.ball_in_hand);
    assert(match.phase==KB_PHASE_BALL_IN_HAND);

    kb_physics_ball_set(&world,0,(kb_vec3){0,-.64,world.profile.ball_radius});
    assert(kb_game_replay_record_shot(&replay,&world,&match,&followup,UINT8_MAX,limit));
    assert(replay.count==2&&replay.records[1].has_cue_placement);
    assert(kb_game_replay_verify(&replay,&verified_world,&verified_match,limit,&failed));
    assert(failed==UINT32_MAX);
    assert(kb_game_authority_hash(&verified_world,&verified_match)==
           kb_game_authority_hash(&world,&match));

    assert(kb_replay_encode(&replay,bytes,sizeof(bytes),&written));
    assert(written==sizeof(bytes)&&kb_replay_decode(bytes,written,&decoded));
    assert(kb_game_replay_verify(&decoded,NULL,NULL,limit,&failed));

    tampered=decoded;tampered.records[0].command.aim_turns++;
    assert(!kb_game_replay_verify(&tampered,NULL,NULL,limit,&failed)&&failed==0);
    tampered=decoded;tampered.records[1].pre_hash^=1u;
    assert(!kb_game_replay_verify(&tampered,NULL,NULL,limit,&failed)&&failed==1);
    tampered=decoded;tampered.records[1].post_hash^=1u;
    assert(!kb_game_replay_verify(&tampered,NULL,NULL,limit,&failed)&&failed==1);
    tampered=decoded;tampered.records[1].resolution.foul=KB_FOUL_INVALID_AUTHORITY;
    assert(!kb_game_replay_verify(&tampered,NULL,NULL,limit,&failed)&&failed==1);
    tampered=decoded;tampered.records[1].cue_x=.61;
    assert(!kb_game_replay_verify(&tampered,NULL,NULL,limit,&failed)&&failed==1);
    tampered=decoded;tampered.header.physics_hash^=1u;
    assert(!kb_game_replay_verify(&tampered,NULL,NULL,limit,&failed));

    bytes[8]^=1u; /* Required replay format version. */
    memset(&tampered,0,sizeof(tampered));
    assert(!kb_replay_decode(bytes,written,&tampered));
    return 0;
}
