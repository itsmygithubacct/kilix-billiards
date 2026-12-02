#ifndef KB_POOL_H
#define KB_POOL_H

/*
 * Game rules for the playable modes: 8-ball, 9-ball and free practice.
 *
 * The canonical v1 8-ball resolver in kb_match.h stays untouched because
 * replays and saves from earlier releases are verified against it.  This
 * module is the richer ruleset used by the interactive game: breaks, the
 * kitchen, 8-on-the-break re-spots, called pockets on the 8, 9-ball's
 * lowest-ball rule and three-foul loss.
 */

#include "kb_match.h"
#include "kb_physics.h"

#include <stdbool.h>
#include <stdint.h>

#define KB_POOL_NO_PLAYER 0xffu
#define KB_POOL_NO_BALL 0xffu
#define KB_POOL_NO_POCKET 0xffu

typedef enum kb_game_type {
    KB_GAME_EIGHT_BALL = 0,
    KB_GAME_NINE_BALL,
    KB_GAME_PRACTICE,
    KB_GAME_TYPE_COUNT
} kb_game_type;

typedef enum kb_pool_phase {
    KB_POOL_BREAK = 0,
    KB_POOL_AIM,
    KB_POOL_BALL_IN_HAND,
    KB_POOL_GAME_OVER
} kb_pool_phase;

typedef enum kb_pool_foul {
    KB_POOL_FOUL_NONE = 0,
    KB_POOL_FOUL_NO_CONTACT,
    KB_POOL_FOUL_WRONG_BALL,
    KB_POOL_FOUL_NO_RAIL,
    KB_POOL_FOUL_SCRATCH,
    KB_POOL_FOUL_ILLEGAL_BREAK
} kb_pool_foul;

typedef enum kb_pool_event {
    KB_POOL_EVENT_NONE = 0,
    KB_POOL_EVENT_GROUP_ASSIGNED,
    KB_POOL_EVENT_EIGHT_RESPOTTED,
    KB_POOL_EVENT_NINE_RESPOTTED,
    KB_POOL_EVENT_WIN_EIGHT,
    KB_POOL_EVENT_WIN_NINE,
    KB_POOL_EVENT_WIN_BREAK_NINE,
    KB_POOL_EVENT_LOSS_EARLY_EIGHT,
    KB_POOL_EVENT_LOSS_EIGHT_FOUL,
    KB_POOL_EVENT_LOSS_EIGHT_WRONG_POCKET,
    KB_POOL_EVENT_LOSS_THREE_FOULS,
    KB_POOL_EVENT_RACK_CLEARED
} kb_pool_event;

typedef struct kb_pool_state {
    kb_game_type type;
    kb_pool_phase phase;
    uint8_t player;      /* shooter, 0 or 1 */
    uint8_t players;     /* 1 for practice, otherwise 2 */
    kb_group group[2];   /* 8-ball groups */
    bool kitchen;        /* ball in hand restricted behind the head string */
    uint8_t fouls[2];    /* consecutive fouls (9-ball) */
    uint8_t winner;      /* KB_POOL_NO_PLAYER until the game ends */
    uint32_t shot_number;
    uint32_t visits[2];  /* turns at the table, for stats */
    uint16_t pocketed;   /* object balls down for good */
} kb_pool_state;

/* Facts gathered while a shot is in motion. */
typedef struct kb_pool_shot {
    uint8_t shooter;
    bool is_break;
    uint8_t called_pocket;        /* used when shooting the 8 */
    uint8_t first_hit;            /* 0 when the cue ball touched nothing */
    bool rail_after_contact;
    bool cue_pocketed;
    uint16_t pocketed;            /* object balls pocketed this shot */
    uint8_t pocket_of[KB_MAX_BALLS];
    uint8_t first_pocketed;       /* order matters for open-table groups */
    uint16_t rail_balls;          /* object balls that touched a cushion */
    uint16_t cue_cushions_before_contact;
    uint16_t contacts;
    uint16_t legal_targets;       /* captured before the shot */
    bool on_eight;
} kb_pool_shot;

typedef struct kb_pool_result {
    kb_pool_foul foul;
    kb_pool_event event;
    bool legal;
    bool continue_turn;
    bool ball_in_hand;
    bool kitchen;
    bool game_over;
    uint8_t winner;
    uint8_t respot_ball;          /* KB_POOL_NO_BALL when none */
    kb_group assigned;            /* group given to the shooter, if any */
    uint16_t scored;              /* balls that count for the shooter */
} kb_pool_result;

void kb_pool_init(kb_pool_state *state, kb_game_type type);
/* Racks the table for the game type; the rack order is seeded. */
void kb_pool_rack(kb_physics_world *world, kb_game_type type, uint64_t seed);
/* Bitmask of balls the shooter may legally contact first. */
uint16_t kb_pool_legal_targets(const kb_pool_state *state, const kb_physics_world *world);
/* True when the shooter is on the 8 (and so must call a pocket). */
bool kb_pool_on_eight(const kb_pool_state *state, const kb_physics_world *world);
/* Balls remaining for a player in 8-ball (group balls still on the table). */
unsigned kb_pool_group_remaining(const kb_physics_world *world, kb_group group);
kb_group kb_pool_ball_group(uint8_t ball);

void kb_pool_shot_begin(kb_pool_shot *shot, const kb_pool_state *state, const kb_physics_world *world,
                        uint8_t called_pocket);
/* Consumes the events the world produced during its last step. */
void kb_pool_shot_record(kb_pool_shot *shot, const kb_physics_world *world);

/* Applies the rules to a finished shot and advances the game state. */
bool kb_pool_resolve(kb_pool_state *state, const kb_pool_shot *shot, kb_pool_result *result);

/* Places a ball on the foot spot, sliding it back along the long string
 * when the spot is occupied. */
bool kb_pool_spot_ball(kb_physics_world *world, uint8_t ball);
/* Head string (kitchen line) in table coordinates. */
double kb_pool_head_string_y(const kb_physics_world *world);
bool kb_pool_cue_placement_valid(const kb_physics_world *world, bool kitchen, double x, double y);
/* Finds a valid cue-ball placement near (x, y). */
bool kb_pool_find_placement(const kb_physics_world *world, bool kitchen, double x, double y, double *out_x,
                            double *out_y);

const char *kb_pool_foul_text(kb_pool_foul foul);
const char *kb_pool_game_name(kb_game_type type);

#endif
