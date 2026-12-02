#ifndef KB_AI_H
#define KB_AI_H

/*
 * CPU opponent.  Candidate shots come from pocket geometry (ghost-ball aim
 * at every legal ball and pocket), each one is simulated with the real
 * physics and rules, and the result is scored for success and the position
 * it leaves.  Difficulty controls search breadth, position play and the
 * human-like execution error added to the chosen shot.  Planning runs in
 * small slices so a frame never stalls.
 */

#include "kb_physics.h"
#include "kb_pool.h"

#include <stdbool.h>
#include <stdint.h>

typedef enum kb_ai_level {
    KB_AI_ROOKIE = 0,
    KB_AI_AMATEUR,
    KB_AI_PRO,
    KB_AI_MASTER,
    KB_AI_LEVEL_COUNT
} kb_ai_level;

typedef struct kb_ai_shot {
    double angle;     /* radians */
    double power;     /* 0..1 */
    double tip_x, tip_y;
    double elevation;
    uint8_t target;   /* intended ball, 0 for a safety or break */
    int pocket;       /* intended pocket, -1 for none */
    bool place_cue;   /* ball in hand: move the cue ball first */
    double cue_x, cue_y;
    bool safety;
    double score;
} kb_ai_shot;

#define KB_AI_MAX_CANDIDATES 160

typedef struct kb_ai_candidate {
    kb_ai_shot shot;
    double geometric;   /* pre-simulation ease estimate */
} kb_ai_candidate;

typedef struct kb_ai {
    kb_ai_level level;
    uint64_t rng;
    kb_pool_state state;
    kb_physics_world world;
    kb_ai_candidate candidates[KB_AI_MAX_CANDIDATES];
    int count, next;
    kb_ai_shot best;
    bool have_best;
    bool done;
    bool ball_in_hand;
    bool safeties_added;
    uint32_t simulations;
} kb_ai;

const char *kb_ai_level_name(kb_ai_level level);
/* Starts planning a shot for the current shooter. */
void kb_ai_begin(kb_ai *ai, const kb_pool_state *state, const kb_physics_world *world, kb_ai_level level,
                 uint64_t seed);
/* Runs at most max_simulations shot simulations; returns true once done. */
bool kb_ai_step(kb_ai *ai, int max_simulations);
/* Final shot with execution error applied.  Valid after kb_ai_step returns
 * true. */
kb_ai_shot kb_ai_result(kb_ai *ai);
/* Plans a shot to completion (tests and the attract-mode demo). */
kb_ai_shot kb_ai_plan(const kb_pool_state *state, const kb_physics_world *world, kb_ai_level level, uint64_t seed);

/* Simulates a shot to rest and resolves it; returns false when the solver
 * fails.  `world` and `state` are updated in place. */
bool kb_ai_simulate(kb_physics_world *world, kb_pool_state *state, const kb_ai_shot *shot, uint8_t called_pocket,
                    kb_pool_result *result, kb_pool_shot *record);

#endif
