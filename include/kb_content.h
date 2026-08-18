#ifndef KB_CONTENT_H
#define KB_CONTENT_H

#include "kb_physics.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KB_RULES_PROFILE_VERSION 1u
#define KB_TABLE_PROFILE_VERSION 1u

typedef struct kb_rules_profile {
    uint8_t minimum_break_object_rails;
    bool called_eight_required;
    bool open_table_eight_neutral;
    bool mixed_group_keeps_open;
    bool foul_ball_in_hand;
} kb_rules_profile;

typedef struct kb_table_profile {
    uint8_t pocket_count,cushion_segment_count,cushion_jaw_count;
    double corner_gap_scale,side_gap_scale,capture_radius_ball_scale;
} kb_table_profile;

typedef struct kb_runtime_content {
    kb_physics_profile physics;
    kb_rules_profile rules;
    kb_table_profile table;
    uint64_t physics_id,rules_id,table_id,compatibility_id;
} kb_runtime_content;

kb_rules_profile kb_rules_default_profile(void);
kb_table_profile kb_table_default_profile(void);
bool kb_rules_profile_valid(const kb_rules_profile *profile);
bool kb_table_profile_valid(const kb_table_profile *profile);
bool kb_rules_profile_parse_json(const char *json,size_t length,kb_rules_profile *out,char *error,size_t error_size);
bool kb_table_profile_parse_json(const char *json,size_t length,kb_table_profile *out,char *error,size_t error_size);
bool kb_rules_profile_load(const char *path,kb_rules_profile *out,char *error,size_t error_size);
bool kb_table_profile_load(const char *path,kb_table_profile *out,char *error,size_t error_size);
uint64_t kb_rules_profile_hash(const kb_rules_profile *profile);
uint64_t kb_table_profile_hash(const kb_table_profile *profile);
uint64_t kb_content_compatibility_id(uint64_t physics_id,uint64_t rules_id,uint64_t table_id);
bool kb_runtime_content_load(const char *physics_path,const char *rules_path,const char *table_path,
                             kb_runtime_content *out,char *error,size_t error_size);

#endif
