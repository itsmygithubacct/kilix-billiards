#ifndef KB_CONTENT_H
#define KB_CONTENT_H

#include "kb_physics.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KB_RULES_MANIFEST_VERSION 1u
#define KB_TABLE_MANIFEST_VERSION 1u

enum {
    KB_RULES_V1_MINIMUM_BREAK_OBJECT_RAILS = 4,
    KB_RULES_V1_CALLED_EIGHT_REQUIRED = 1,
    KB_RULES_V1_OPEN_TABLE_EIGHT_WRONG_FIRST = 1,
    KB_RULES_V1_MIXED_GROUP_KEEPS_OPEN = 1,
    KB_RULES_V1_FOUL_BALL_IN_HAND = 1
};

typedef struct kb_rules_manifest_v1 {
    uint8_t minimum_break_object_rails;
    bool called_eight_required;
    bool open_table_eight_wrong_first;
    bool mixed_group_keeps_open;
    bool foul_ball_in_hand;
} kb_rules_manifest_v1;

typedef struct kb_table_manifest_v1 {
    uint8_t pocket_count,cushion_segment_count,cushion_jaw_count;
    double corner_gap_scale,side_gap_scale,capture_radius_ball_scale;
} kb_table_manifest_v1;

typedef struct kb_runtime_content {
    kb_physics_profile physics;
    kb_rules_manifest_v1 rules_manifest;
    kb_table_manifest_v1 table_manifest;
    uint64_t physics_id,rules_id,table_id,compatibility_id;
} kb_runtime_content;

kb_rules_manifest_v1 kb_rules_manifest_v1_canonical(void);
kb_table_manifest_v1 kb_table_manifest_v1_canonical(void);
bool kb_rules_manifest_v1_matches_canonical(const kb_rules_manifest_v1 *manifest);
bool kb_table_manifest_v1_matches_canonical(const kb_table_manifest_v1 *manifest);
bool kb_rules_manifest_v1_parse_json(const char *json,size_t length,kb_rules_manifest_v1 *out,char *error,size_t error_size);
bool kb_table_manifest_v1_parse_json(const char *json,size_t length,kb_table_manifest_v1 *out,char *error,size_t error_size);
bool kb_rules_manifest_v1_load(const char *path,kb_rules_manifest_v1 *out,char *error,size_t error_size);
bool kb_table_manifest_v1_load(const char *path,kb_table_manifest_v1 *out,char *error,size_t error_size);
uint64_t kb_rules_manifest_v1_identity(const kb_rules_manifest_v1 *manifest);
uint64_t kb_table_manifest_v1_identity(const kb_table_manifest_v1 *manifest);
uint64_t kb_content_compatibility_id(uint64_t physics_id,uint64_t rules_id,uint64_t table_id);
/* The compiled canonical content with physics version 1 (0.2 saves and
 * replays) or 2 (current). */
kb_runtime_content kb_runtime_content_canonical(unsigned physics_version);
bool kb_runtime_content_load_canonical(const char *physics_path,const char *rules_path,const char *table_path,
                             kb_runtime_content *out,char *error,size_t error_size);

#endif
