#include "kb_app.h"
#include "kb_content.h"
#include "kb_game.h"
#include "kb_persist.h"
#include "kb_profile.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MUTATIONS_PER_BYTE = 3 };

static const char rules_json[] =
    "{\"schema\":\"kilix-billiards-rules-8ball-manifest\",\"version\":1,\"contract\":\"immutable-canonical\","
    "\"minimum_break_object_rails\":4,\"called_eight_required\":true,"
    "\"open_table_eight_wrong_first\":true,\"mixed_group_keeps_open\":true,"
    "\"foul_ball_in_hand\":true}";
static const char table_json[] =
    "{\"schema\":\"kilix-billiards-table-standard-manifest\",\"version\":1,\"contract\":\"immutable-canonical\",\"pocket_count\":6,"
    "\"cushion_segment_count\":6,\"cushion_jaw_count\":12,"
    "\"corner_gap_scale\":1.12,\"side_gap_scale\":1.18,"
    "\"capture_radius_ball_scale\":0.28}";
static const char physics_json[] =
    "{\"schema\":\"kilix-billiards-physics\",\"version\":1,\"contract\":\"immutable-canonical\",\"units\":\"SI\","
    "\"ball_radius\":0.028575,\"ball_mass\":0.17,\"table_half_width\":0.635,"
    "\"table_half_length\":1.27,\"pocket_radius\":0.065,\"gravity\":9.80665,"
    "\"ball_restitution\":0.93,\"cushion_restitution\":0.78,"
    "\"contact_friction\":0.06,\"sliding_friction\":0.20,"
    "\"rolling_friction\":0.012,\"spinning_friction\":0.035,"
    "\"slide_speed\":0.04,\"sleep_linear_speed\":0.006,"
    "\"sleep_angular_speed\":0.12,\"sleep_ticks\":30,\"toi_epsilon\":1e-9,"
    "\"simultaneous_epsilon\":1e-8,\"collision_slop\":1e-6,"
    "\"correction_cap\":0.002}";

static uint8_t mutation(uint8_t value, unsigned variant) {
    static const uint8_t masks[MUTATIONS_PER_BYTE] = {1u, 0x80u, 0xffu};
    return (uint8_t)(value ^ masks[variant]);
}

static kb_runtime_content defaults(void) {
    kb_runtime_content c;
    memset(&c, 0, sizeof(c));
    c.physics = kb_physics_default_profile();
    c.rules_manifest = kb_rules_manifest_v1_canonical();
    c.table_manifest = kb_table_manifest_v1_canonical();
    c.physics_id = kb_physics_profile_hash(&c.physics);
    c.rules_id = kb_rules_manifest_v1_identity(&c.rules_manifest);
    c.table_id = kb_table_manifest_v1_identity(&c.table_manifest);
    c.compatibility_id = kb_content_compatibility_id(
        c.physics_id, c.rules_id, c.table_id);
    return c;
}

static void replay_corpus(void) {
    uint8_t encoded[KB_REPLAY_HEADER_SIZE + KB_REPLAY_RECORD_SIZE], changed[sizeof encoded];
    kb_replay replay, out, sentinel;
    kb_replay_record record;
    size_t written = 0;
    kb_game_replay_init(&replay, UINT64_C(42));
    memset(&record, 0, sizeof(record));
    record.command.power = 1u;
    record.pre_hash = UINT64_C(1);
    record.post_hash = UINT64_C(2);
    record.resolution.foul = KB_FOUL_NO_CONTACT;
    record.resolution.ball_in_hand = true;
    record.resolution.winner = UINT8_MAX;
    assert(kb_replay_append(&replay, &record));
    assert(kb_replay_encode(&replay, encoded, sizeof(encoded), &written));
    assert(written == sizeof(encoded) && kb_replay_decode(encoded, written, &out));
    memset(&sentinel, 0xa5, sizeof(sentinel));
    for (size_t n = 0; n < written; ++n) {
        out = sentinel;
        assert(!kb_replay_decode(encoded, n, &out));
        assert(memcmp(&out, &sentinel, sizeof(out)) == 0);
    }
    for (size_t i = 0; i < written; ++i) for (unsigned v = 0; v < MUTATIONS_PER_BYTE; ++v) {
        memcpy(changed, encoded, written);
        changed[i] = mutation(changed[i], v);
        out = sentinel;
        if (!kb_replay_decode(changed, written, &out))
            assert(memcmp(&out, &sentinel, sizeof(out)) == 0);
        else assert(kb_replay_header_valid(&out.header));
    }
}

static void save_corpus(void) {
    uint8_t encoded[KB_MATCH_SAVE_MAX_SIZE], changed[KB_MATCH_SAVE_MAX_SIZE + 1u];
    kb_runtime_content content = defaults();
    kb_physics_world world, out_world, sentinel_world;
    kb_match match, out_match, sentinel_match;
    size_t written = 0;
    assert(kb_game_begin_profile(&world, &match, UINT64_C(77), &content.physics));
    assert(kb_match_save_encode_content(&match, &world, &content,
                                        encoded, sizeof(encoded), &written));
    assert(kb_match_save_decode_content(encoded, written, &content,
                                        &out_match, &out_world));
    memset(&sentinel_match, 0xa5, sizeof(sentinel_match));
    memset(&sentinel_world, 0x5a, sizeof(sentinel_world));
#define REJECTED_SAVE(data,length) do { \
    out_match = sentinel_match; out_world = sentinel_world; \
    assert(!kb_match_save_decode_content((data), (length), &content, &out_match, &out_world)); \
    assert(memcmp(&out_match, &sentinel_match, sizeof(out_match)) == 0); \
    assert(memcmp(&out_world, &sentinel_world, sizeof(out_world)) == 0); \
} while (0)
    for (size_t n = 0; n < written; ++n) REJECTED_SAVE(encoded, n);
    memcpy(changed, encoded, written); changed[written] = 0u;
    REJECTED_SAVE(changed, written + 1u);
    for (size_t i = 0; i < written; ++i) for (unsigned v = 0; v < MUTATIONS_PER_BYTE; ++v) {
        memcpy(changed, encoded, written);
        changed[i] = mutation(changed[i], v);
        out_match = sentinel_match; out_world = sentinel_world;
        if (!kb_match_save_decode_content(changed, written, &content,
                                          &out_match, &out_world)) {
            assert(memcmp(&out_match, &sentinel_match, sizeof(out_match)) == 0);
            assert(memcmp(&out_world, &sentinel_world, sizeof(out_world)) == 0);
        } else assert(kb_physics_world_valid(&out_world));
    }
#undef REJECTED_SAVE
}

static void json_one(const char *json, size_t length, unsigned kind) {
    char *changed = malloc(length + 2u);
    char error[96];
    assert(changed != NULL);
    for (size_t n = 0; n < length; ++n) {
        kb_physics_profile p, ps; kb_rules_manifest_v1 r, rs; kb_table_manifest_v1 t, ts;
        memset(&ps, 0xa5, sizeof(ps)); memset(&rs, 0xa5, sizeof(rs)); memset(&ts, 0xa5, sizeof(ts));
        p=ps;r=rs;t=ts;
        if (kind == 0u) { assert(!kb_physics_profile_parse_json(json,n,&p,error,sizeof error)); assert(memcmp(&p,&ps,sizeof p)==0); }
        else if (kind == 1u) { assert(!kb_rules_manifest_v1_parse_json(json,n,&r,error,sizeof error)); assert(memcmp(&r,&rs,sizeof r)==0); }
        else { assert(!kb_table_manifest_v1_parse_json(json,n,&t,error,sizeof error)); assert(memcmp(&t,&ts,sizeof t)==0); }
    }
    for (size_t i = 0; i < length; ++i) for (unsigned v = 0; v < MUTATIONS_PER_BYTE; ++v) {
        bool ok; memcpy(changed,json,length); changed[i]=(char)mutation((uint8_t)changed[i],v);
        if (kind == 0u) { kb_physics_profile p, before;memset(&before,0xa5,sizeof before);p=before;ok=kb_physics_profile_parse_json(changed,length,&p,error,sizeof error);if(!ok)assert(memcmp(&p,&before,sizeof p)==0);else assert(kb_physics_profile_valid(&p)); }
        else if (kind == 1u) { kb_rules_manifest_v1 p,before;memset(&before,0xa5,sizeof before);p=before;ok=kb_rules_manifest_v1_parse_json(changed,length,&p,error,sizeof error);if(!ok)assert(memcmp(&p,&before,sizeof p)==0);else assert(kb_rules_manifest_v1_matches_canonical(&p)); }
        else { kb_table_manifest_v1 p,before;memset(&before,0xa5,sizeof before);p=before;ok=kb_table_manifest_v1_parse_json(changed,length,&p,error,sizeof error);if(!ok)assert(memcmp(&p,&before,sizeof p)==0);else assert(kb_table_manifest_v1_matches_canonical(&p)); }
    }
    memcpy(changed,json,length);changed[length]=' ';changed[length+1]='x';
    if(kind==0u){kb_physics_profile p;assert(!kb_physics_profile_parse_json(changed,length+2u,&p,error,sizeof error));}
    else if(kind==1u){kb_rules_manifest_v1 p;assert(!kb_rules_manifest_v1_parse_json(changed,length+2u,&p,error,sizeof error));}
    else{kb_table_manifest_v1 p;assert(!kb_table_manifest_v1_parse_json(changed,length+2u,&p,error,sizeof error));}
    free(changed);
}

static void cli_corpus(void) {
    static const char *tokens[] = {"--selftest","42","100","--rules-test",
        "--practice","--backend","gl","--renderer=scalar","--physics-profile",
        "profile.json","--verify-replay","replay.kbr","--asset-check"};
    kb_options out, sentinel;
    char storage[64]; char *argv[2]={(char *)"kilix-billiards",storage};
    memset(&sentinel,0xa5,sizeof sentinel);
    for(size_t k=0;k<sizeof tokens/sizeof tokens[0];++k){size_t n=strlen(tokens[k]);assert(n<sizeof storage);
      for(size_t i=0;i<n;++i)for(unsigned v=0;v<MUTATIONS_PER_BYTE;++v){memcpy(storage,tokens[k],n+1u);storage[i]=(char)mutation((uint8_t)storage[i],v);out=sentinel;if(!kb_parse_options(2,argv,&out))assert(memcmp(&out,&sentinel,sizeof out)==0);}}
    {char *bad1[]={(char*)"kilix-billiards",(char*)"--selftest",(char*)"+1",(char*)"1"};out=sentinel;assert(!kb_parse_options(4,bad1,&out)&&memcmp(&out,&sentinel,sizeof out)==0);}
    {char *bad2[]={(char*)"kilix-billiards",(char*)"--backend",(char*)"gl",(char*)"--rules-test"};out=sentinel;assert(!kb_parse_options(4,bad2,&out)&&memcmp(&out,&sentinel,sizeof out)==0);}
    out=sentinel;assert(!kb_parse_options(0,argv,&out)&&memcmp(&out,&sentinel,sizeof out)==0);
}

int main(void) {
    replay_corpus(); save_corpus();
    json_one(physics_json,strlen(physics_json),0u);
    json_one(rules_json,strlen(rules_json),1u);
    json_one(table_json,strlen(table_json),2u);
    cli_corpus();
    puts("bounded loader/CLI fuzz smoke passed");
    return 0;
}
