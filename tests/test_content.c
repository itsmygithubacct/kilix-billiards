#include "kb_content.h"
#include "kb_game.h"
#include "kb_profile.h"
#include "kb_table.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char rules_json[]="{\"schema\":\"kilix-billiards-rules-8ball-manifest\",\"version\":1,\"contract\":\"immutable-canonical\",\"minimum_break_object_rails\":4,\"called_eight_required\":true,\"open_table_eight_wrong_first\":true,\"mixed_group_keeps_open\":true,\"foul_ball_in_hand\":true}";
static const char table_json[]="{\"schema\":\"kilix-billiards-table-standard-manifest\",\"version\":1,\"contract\":\"immutable-canonical\",\"pocket_count\":6,\"cushion_segment_count\":6,\"cushion_jaw_count\":12,\"corner_gap_scale\":1.12,\"side_gap_scale\":1.18,\"capture_radius_ball_scale\":0.28}";

int main(void)
{
    kb_rules_manifest_v1 rules={0},unchanged_rules={99,false,false,false,false};
    kb_table_manifest_v1 table={0},unchanged_table={99,98,97,9,8,7};
    kb_runtime_content content;kb_replay replay;char error[128];
    char duplicate[512],unknown[512],nonfinite[512],missing[512],oversize[4097];
    assert(kb_rules_manifest_v1_parse_json(rules_json,strlen(rules_json),&rules,error,sizeof error));
    assert(kb_table_manifest_v1_parse_json(table_json,strlen(table_json),&table,error,sizeof error));
    assert(kb_rules_manifest_v1_matches_canonical(&rules)&&kb_table_manifest_v1_matches_canonical(&table));
    assert(rules.minimum_break_object_rails==KB_RULES_V1_MINIMUM_BREAK_OBJECT_RAILS);
    assert(rules.open_table_eight_wrong_first==KB_RULES_V1_OPEN_TABLE_EIGHT_WRONG_FIRST);
    assert(table.pocket_count==KB_POCKET_COUNT&&table.cushion_segment_count==KB_CUSHION_SEGMENT_COUNT);
    assert(table.corner_gap_scale==KB_TABLE_V1_CORNER_GAP_SCALE);
    assert(kb_rules_manifest_v1_identity(&rules)&&kb_table_manifest_v1_identity(&table));
    assert(kb_rules_manifest_v1_identity(&rules)!=kb_table_manifest_v1_identity(&table));
    assert(kb_rules_manifest_v1_load("content/rules-8ball-v1.json",&rules,error,sizeof error));
    assert(kb_table_manifest_v1_load("content/table-standard-v1.json",&table,error,sizeof error));
    {
        /* Versions 1 and 2 stay loadable and keep their identities; the files
         * match the compiled canonical content for every version. */
        kb_runtime_content legacy, v1 = kb_runtime_content_canonical(1u), v2 = kb_runtime_content_canonical(2u);
        assert(kb_runtime_content_load_canonical("content/physics-v1.json","content/rules-8ball-v1.json",
                                       "content/table-standard-v1.json",&legacy,error,sizeof error));
        assert(legacy.physics_id==v1.physics_id&&legacy.compatibility_id==v1.compatibility_id);
        assert(legacy.physics_id==UINT64_C(0x3ee34294d8063b90));
        assert(kb_physics_profile_canonical_version(&legacy.physics)==1u);
        assert(v1.physics_id!=v2.physics_id&&v1.compatibility_id!=v2.compatibility_id);
        assert(kb_runtime_content_load_canonical("content/physics-v2.json","content/rules-8ball-v1.json",
                                       "content/table-standard-v1.json",&content,error,sizeof error));
        assert(content.physics_id==v2.physics_id&&content.compatibility_id==v2.compatibility_id);
        assert(kb_physics_profile_canonical_version(&content.physics)==2u);
        /* Version 3 is the default for new games. */
        {kb_runtime_content v3=kb_runtime_content_canonical(3u);
         assert(v3.physics_id!=v2.physics_id&&v3.compatibility_id!=v2.compatibility_id);
         assert(kb_runtime_content_load_canonical("content/physics-v3.json","content/rules-8ball-v1.json",
                                        "content/table-standard-v1.json",&content,error,sizeof error));
         assert(content.physics_id==v3.physics_id&&content.compatibility_id==v3.compatibility_id);
         assert(content.physics_id==UINT64_C(0x6a5e067c4b0fb43a));
         assert(kb_physics_profile_canonical_version(&content.physics)==3u);}
    }
    assert(content.physics_id==kb_physics_profile_hash(&content.physics));
    assert(content.rules_id==kb_rules_manifest_v1_identity(&rules)&&content.table_id==kb_table_manifest_v1_identity(&table));
    assert(content.compatibility_id==kb_content_compatibility_id(content.physics_id,content.rules_id,content.table_id));
    kb_game_replay_init(&replay,42);
    assert(replay.header.compatibility_id==content.compatibility_id&&replay.header.physics_hash==content.physics_id&&
           replay.header.rules_hash==content.rules_id&&replay.header.table_hash==content.table_id);

    (void)snprintf(duplicate,sizeof duplicate,"%.*s,\"version\":1}",(int)strlen(rules_json)-1,rules_json);
    rules=unchanged_rules;assert(!kb_rules_manifest_v1_parse_json(duplicate,strlen(duplicate),&rules,error,sizeof error));
    assert(!memcmp(&rules,&unchanged_rules,sizeof rules));
    (void)snprintf(unknown,sizeof unknown,"%.*s,\"surprise\":true}",(int)strlen(table_json)-1,table_json);
    table=unchanged_table;assert(!kb_table_manifest_v1_parse_json(unknown,strlen(unknown),&table,error,sizeof error));
    assert(!memcmp(&table,&unchanged_table,sizeof table));
    (void)snprintf(nonfinite,sizeof nonfinite,"{\"schema\":\"kilix-billiards-table-standard-manifest\",\"version\":1,\"contract\":\"immutable-canonical\",\"pocket_count\":6,\"cushion_segment_count\":6,\"cushion_jaw_count\":12,\"corner_gap_scale\":NaN,\"side_gap_scale\":1.18,\"capture_radius_ball_scale\":0.28}");
    assert(!kb_table_manifest_v1_parse_json(nonfinite,strlen(nonfinite),&table,error,sizeof error));
    (void)snprintf(missing,sizeof missing,"{\"schema\":\"kilix-billiards-rules-8ball-manifest\",\"version\":1}");
    assert(!kb_rules_manifest_v1_parse_json(missing,strlen(missing),&rules,error,sizeof error));
    assert(!kb_rules_manifest_v1_parse_json("{}",2,&rules,error,sizeof error));
    assert(!kb_rules_manifest_v1_parse_json(rules_json,strlen(rules_json)-1,&rules,error,sizeof error));
    memset(oversize,' ',sizeof oversize);assert(!kb_table_manifest_v1_parse_json(oversize,sizeof oversize,&table,error,sizeof error));
    {const char *wrong="{\"schema\":\"kilix-billiards-rules-8ball-manifest\",\"version\":1,\"contract\":\"immutable-canonical\",\"minimum_break_object_rails\":16,\"called_eight_required\":true,\"open_table_eight_wrong_first\":true,\"mixed_group_keeps_open\":true,\"foul_ball_in_hand\":true}";
     assert(!kb_rules_manifest_v1_parse_json(wrong,strlen(wrong),&rules,error,sizeof error));}
    {const char *unsupported="{\"schema\":\"kilix-billiards-table-standard-manifest\",\"version\":1,\"contract\":\"immutable-canonical\",\"pocket_count\":5,\"cushion_segment_count\":6,\"cushion_jaw_count\":12,\"corner_gap_scale\":1.12,\"side_gap_scale\":1.18,\"capture_radius_ball_scale\":0.28}";
     assert(!kb_table_manifest_v1_parse_json(unsupported,strlen(unsupported),&table,error,sizeof error));assert(strstr(error,"immutable canonical"));}
    {kb_rules_manifest_v1 changed=rules;changed.open_table_eight_wrong_first=false;
     assert(!kb_rules_manifest_v1_matches_canonical(&changed));assert(kb_rules_manifest_v1_identity(&changed)==0);}
    puts("runtime content manifest tests passed");
    return 0;
}
