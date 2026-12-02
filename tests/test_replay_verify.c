#include "kb_content.h"
#include "kb_game.h"
#include "kb_profile.h"
#include "kb_table.h"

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
    kb_runtime_content content={0},mismatch;

    content.physics=kb_physics_default_profile();content.physics.rolling_friction=.013;
    content.rules_manifest=kb_rules_manifest_v1_canonical();content.table_manifest=kb_table_manifest_v1_canonical();
    content.physics_id=kb_physics_profile_hash(&content.physics);
    content.rules_id=kb_rules_manifest_v1_identity(&content.rules_manifest);content.table_id=kb_table_manifest_v1_identity(&content.table_manifest);
    content.compatibility_id=kb_content_compatibility_id(content.physics_id,content.rules_id,content.table_id);
    assert(kb_game_begin_profile(&world,&match,seed,&content.physics));
    assert(kb_game_replay_init_content(&replay,seed,&content));
    assert(kb_game_replay_record_shot_content(&replay,&world,&match,&miss,UINT8_MAX,&content,limit));
    assert(replay.count==1&&replay.records[0].resolution.ball_in_hand);
    assert(match.phase==KB_PHASE_BALL_IN_HAND);

    kb_physics_ball_set(&world,0,(kb_vec3){0,-.64,world.profile.ball_radius});
    assert(kb_game_replay_record_shot_content(&replay,&world,&match,&followup,UINT8_MAX,&content,limit));
    assert(replay.count==2&&replay.records[1].has_cue_placement);
    assert(kb_game_replay_verify_content(&replay,&content,&verified_world,&verified_match,limit,&failed));
    assert(failed==UINT32_MAX);
    assert(kb_game_authority_hash_content(&verified_world,&verified_match,&content)==
           kb_game_authority_hash_content(&world,&match,&content));

    assert(kb_replay_encode(&replay,bytes,sizeof(bytes),&written));
    assert(written==sizeof(bytes)&&kb_replay_decode(bytes,written,&decoded));
    assert(kb_game_replay_verify_content(&decoded,&content,NULL,NULL,limit,&failed));
    {uint8_t changed[sizeof bytes];size_t base=KB_REPLAY_HEADER_SIZE;
#define REJECT_BYTE(offset,value) do{memcpy(changed,bytes,sizeof changed);changed[(offset)]=(uint8_t)(value);assert(!kb_replay_decode(changed,sizeof changed,&tampered));}while(0)
     REJECT_BYTE(16,bytes[16]^1u);       /* Compatibility/header identity. */
     memcpy(changed,bytes,sizeof changed);changed[base+2]=changed[base+3]=0;assert(!kb_replay_decode(changed,sizeof changed,&tampered));
     REJECT_BYTE(base+9,0xff);           /* Elevation exceeds authority limit. */
     REJECT_BYTE(base+10,KB_POCKET_COUNT);REJECT_BYTE(base+11,2);
     REJECT_BYTE(base+44,0xff);REJECT_BYTE(base+45,2);REJECT_BYTE(base+46,2);
     REJECT_BYTE(base+47,2);REJECT_BYTE(base+48,2);REJECT_BYTE(base+49,2);
     REJECT_BYTE(base+50,3);REJECT_BYTE(base+53,1);
     memcpy(changed,bytes,sizeof changed);memset(changed+base+28,0,8);assert(!kb_replay_decode(changed,sizeof changed,&tampered));
#undef REJECT_BYTE
    }

    mismatch=content;mismatch.physics=kb_physics_default_profile();mismatch.physics_id=kb_physics_profile_hash(&mismatch.physics);
    mismatch.compatibility_id=kb_content_compatibility_id(mismatch.physics_id,mismatch.rules_id,mismatch.table_id);
    failed=0;assert(!kb_game_replay_verify_content(&decoded,&mismatch,NULL,NULL,limit,&failed));
    assert(failed==UINT32_MAX); /* Profile mismatch fails before record zero. */
    {kb_runtime_content changed=content;uint64_t authority=kb_game_authority_hash_content(&world,&match,&content);
     changed.rules_id^=1u;assert(kb_game_authority_hash_content(&world,&match,&changed)==0);
     changed=content;changed.table_id^=1u;assert(kb_game_authority_hash_content(&world,&match,&changed)==0);
     changed=content;changed.compatibility_id^=1u;assert(kb_game_authority_hash_content(&world,&match,&changed)==0);
     assert(authority&&authority!=kb_game_authority_hash(&world,&match));}
    assert(!kb_game_replay_verify(&decoded,NULL,NULL,limit,&failed)); /* Default wrapper cannot mis-replay custom physics. */

    tampered=decoded;tampered.records[0].command.aim_turns++;
    assert(!kb_game_replay_verify_content(&tampered,&content,NULL,NULL,limit,&failed)&&failed==0);
    tampered=decoded;tampered.records[1].pre_hash^=1u;
    assert(!kb_game_replay_verify_content(&tampered,&content,NULL,NULL,limit,&failed)&&failed==1);
    tampered=decoded;tampered.records[1].post_hash^=1u;
    assert(!kb_game_replay_verify_content(&tampered,&content,NULL,NULL,limit,&failed)&&failed==1);
    tampered=decoded;tampered.records[1].resolution.foul=KB_FOUL_INVALID_AUTHORITY;
    assert(!kb_game_replay_verify_content(&tampered,&content,NULL,NULL,limit,&failed)&&failed==1);
    tampered=decoded;tampered.records[1].cue_x=.61;
    assert(!kb_game_replay_verify_content(&tampered,&content,NULL,NULL,limit,&failed)&&failed==1);
    tampered=decoded;tampered.header.physics_hash^=1u;
    assert(!kb_game_replay_verify_content(&tampered,&content,NULL,NULL,limit,&failed));
    tampered=decoded;tampered.header.rules_hash^=1u;tampered.header.compatibility_id=
        kb_content_compatibility_id(tampered.header.physics_hash,tampered.header.rules_hash,tampered.header.table_hash);
    failed=0;assert(!kb_game_replay_verify_content(&tampered,&content,NULL,NULL,limit,&failed)&&failed==UINT32_MAX);
    tampered=decoded;tampered.header.table_hash^=1u;tampered.header.compatibility_id=
        kb_content_compatibility_id(tampered.header.physics_hash,tampered.header.rules_hash,tampered.header.table_hash);
    failed=0;assert(!kb_game_replay_verify_content(&tampered,&content,NULL,NULL,limit,&failed)&&failed==UINT32_MAX);

    tampered=decoded;tampered.records[0].command.elevation=12001;
    assert(!kb_replay_encode(&tampered,bytes,sizeof bytes,&written));
    tampered=decoded;tampered.records[0].has_cue_placement=false;tampered.records[0].cue_x=.1;
    assert(!kb_replay_encode(&tampered,bytes,sizeof bytes,&written));
    tampered=decoded;tampered.records[0].resolution.legal=!tampered.records[0].resolution.legal;
    assert(!kb_replay_encode(&tampered,bytes,sizeof bytes,&written));

    bytes[8]^=1u; /* Required replay format version. */
    memset(&tampered,0,sizeof(tampered));
    assert(!kb_replay_decode(bytes,written,&tampered));
    /* Replays recorded with physics v1 keep verifying against v1 content, and
     * a replay never verifies against the other version's content. */
    for (unsigned version = 1; version <= 2; ++version) {
        kb_runtime_content own = kb_runtime_content_canonical(version), other = kb_runtime_content_canonical(3u - version);
        kb_replay rec;
        kb_shot_command_v1 brk = {16384, 65535, 0, 0, 0};
        uint32_t at = 0;
        assert(kb_game_begin_profile(&world, &match, 1337, &own.physics));
        assert(kb_game_replay_init_content(&rec, 1337, &own));
        assert(kb_game_replay_record_shot_content(&rec, &world, &match, &brk, 255, &own, limit));
        assert(kb_game_replay_verify_content(&rec, &own, &verified_world, &verified_match, limit, &at));
        assert(kb_physics_hash(&verified_world) == kb_physics_hash(&world));
        assert(!kb_game_replay_verify_content(&rec, &other, NULL, NULL, limit, &at));
    }
    return 0;
}
