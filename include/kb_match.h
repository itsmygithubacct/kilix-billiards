#ifndef KB_MATCH_H
#define KB_MATCH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KB_BALL_COUNT 16u
#define KB_MAX_JOURNAL_EVENTS 192u
#define KB_MAX_REPLAY_SHOTS 256u
#define KB_REPLAY_HEADER_SIZE 56u
#define KB_REPLAY_RECORD_SIZE 58u

typedef enum kb_match_phase {
    KB_PHASE_TITLE, KB_PHASE_MODE_SELECT, KB_PHASE_RACKED, KB_PHASE_BREAK_AIM,
    KB_PHASE_AIM, KB_PHASE_BALL_IN_HAND, KB_PHASE_SHOT_IN_MOTION,
    KB_PHASE_RESOLVE_SHOT, KB_PHASE_PAUSED, KB_PHASE_GAME_OVER,
    KB_PHASE_REPLAY_VIEW
} kb_match_phase;

typedef enum kb_group { KB_GROUP_OPEN, KB_GROUP_SOLIDS, KB_GROUP_STRIPES } kb_group;
typedef enum kb_foul {
    KB_FOUL_NONE, KB_FOUL_NO_CONTACT, KB_FOUL_WRONG_FIRST_BALL,
    KB_FOUL_NO_RAIL_OR_POCKET, KB_FOUL_SCRATCH, KB_FOUL_ILLEGAL_BREAK,
    KB_FOUL_INVALID_AUTHORITY
} kb_foul;
typedef enum kb_journal_event_kind {
    KB_JOURNAL_EVENT_BALL_CONTACT,
    KB_JOURNAL_EVENT_CUSHION,
    KB_JOURNAL_EVENT_POCKET
} kb_journal_event_kind;

typedef struct kb_shot_command_v1 {
    uint16_t aim_turns;
    uint16_t power;
    int16_t tip_x;
    int16_t tip_y;
    uint16_t elevation;
} kb_shot_command_v1;

typedef struct kb_journal_event {
    uint32_t tick;
    uint16_t subtick;
    uint8_t kind;
    uint8_t ball_a;
    uint8_t ball_b_or_static;
} kb_journal_event;

typedef struct kb_shot_journal {
    uint8_t shooter;
    uint8_t first_object;
    uint8_t called_pocket;
    bool is_break;
    bool cue_scratch;
    bool rail_or_pocket_after_contact;
    bool solver_exhausted;
    bool invalid_state;
    kb_group pre_group[2];
    kb_journal_event events[KB_MAX_JOURNAL_EVENTS];
    uint16_t event_count;
} kb_shot_journal;

typedef struct kb_shot_resolution {
    kb_foul foul;
    bool legal;
    bool continue_turn;
    bool ball_in_hand;
    bool game_over;
    uint8_t winner;
    kb_group assigned_group;
    uint16_t pocketed_mask;
} kb_shot_resolution;

typedef struct kb_match {
    kb_match_phase phase;
    kb_match_phase paused_phase;
    uint8_t current_player;
    kb_group group[2];
    uint16_t pocketed_mask;
    uint32_t shot_number;
    uint64_t authority_tick;
    uint64_t rack_seed;
    kb_shot_journal journal;
    kb_shot_resolution last_resolution;
} kb_match;

typedef struct kb_replay_header {
    uint64_t compatibility_id;
    uint64_t physics_hash;
    /* Stable v2 wire field names; values are canonical manifest identities. */
    uint64_t rules_hash;
    uint64_t table_hash;
    uint64_t rack_seed;
} kb_replay_header;

typedef struct kb_replay_record {
    kb_shot_command_v1 command;
    uint8_t called_pocket;
    bool has_cue_placement;
    double cue_x;
    double cue_y;
    uint64_t pre_hash;
    uint64_t post_hash;
    kb_shot_resolution resolution;
} kb_replay_record;

typedef struct kb_replay {
    kb_replay_header header;
    kb_replay_record records[KB_MAX_REPLAY_SHOTS];
    uint32_t count;
} kb_replay;

void kb_match_init(kb_match *match, uint64_t rack_seed);
void kb_rack_order(uint64_t rack_seed, uint8_t object_balls[15]);
bool kb_match_transition(kb_match *match, kb_match_phase next);
bool kb_match_pause(kb_match *match);
bool kb_match_resume(kb_match *match);
bool kb_match_place_cue_ball(kb_match *match);
bool kb_match_begin_shot(kb_match *match, uint8_t called_pocket);
bool kb_match_record_event(kb_match *match, kb_journal_event event);
bool kb_match_finish_shot(kb_match *match);

bool kb_rules_resolve_8ball(const kb_match *match, const kb_shot_journal *journal,
                            kb_shot_resolution *out);
bool kb_ball_in_hand_position_valid(double x, double y, double radius,
                                    double half_width, double half_length,
                                    double ball_xy[KB_BALL_COUNT][2],
                                    uint16_t active_mask);

bool kb_shot_command_valid(const kb_shot_command_v1 *command, uint16_t max_elevation);
bool kb_shot_from_ui(double aim_turns, double power, double tip_x, double tip_y,
                     double elevation, uint16_t max_elevation,
                     kb_shot_command_v1 *out);

uint64_t kb_match_hash(const kb_match *match);
bool kb_replay_append(kb_replay *replay, const kb_replay_record *record);
bool kb_replay_header_valid(const kb_replay_header *header);
bool kb_replay_record_valid(const kb_replay_record *record);
size_t kb_replay_encoded_size(const kb_replay *replay);
bool kb_replay_encode(const kb_replay *replay, uint8_t *dst, size_t capacity, size_t *written);
bool kb_replay_decode(const uint8_t *src, size_t size, kb_replay *out);

#endif
