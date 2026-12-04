#ifndef KB_GAME_RECORD_H
#define KB_GAME_RECORD_H

/*
 * Whole-game replays of interactive 8-ball and 9-ball games.
 *
 * kb_replay (kb_match.h) is the quantized 8-ball authority log used by
 * --verify-replay since 0.2.  A game record instead stores every shot of a
 * game exactly as the session played it: the strike, the cue-ball placement,
 * how many physics ticks the shot ran and the resulting world and rules
 * state.  Replaying it from the rack seed through kb_pool reproduces the game
 * bit for bit, and the stored state hashes prove that it did.
 *
 * Wire format (little-endian): a 48-byte header, magic "KBGAME1\0", then
 * one 76-byte record per shot.  See src/replay.c.
 */

#include "kb_physics.h"
#include "kb_pool.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KB_GAME_RECORD_MAX_SHOTS 600u
#define KB_GAME_RECORD_HEADER_SIZE 48u
#define KB_GAME_RECORD_SHOT_SIZE 76u
#define KB_GAME_RECORD_MAX_SIZE \
    (KB_GAME_RECORD_HEADER_SIZE + KB_GAME_RECORD_MAX_SHOTS * KB_GAME_RECORD_SHOT_SIZE)

typedef struct kb_game_record_shot {
    /* The strike as the session made it (power is clamped when replayed,
     * exactly as the session clamps it). */
    double angle, power, tip_x, tip_y, elevation;
    bool is_break;
    uint8_t called_pocket;  /* KB_POOL_NO_POCKET when none */
    /* Set when the cue ball was placed (ball in hand, kitchen) since the
     * previous shot; the replay puts it at cue_x, cue_y. */
    bool placed;
    double cue_x, cue_y;
    uint32_t ticks;         /* physics steps from the strike to the result */
    /* Result, checked when replayed. */
    uint8_t foul;           /* kb_pool_foul */
    bool continue_turn, game_over;
    uint8_t winner;
    uint16_t scored;
    uint64_t state_hash;    /* kb_game_record_state_hash after the shot */
} kb_game_record_shot;

typedef struct kb_game_record {
    uint64_t physics_id;    /* kb_physics_profile_hash of the profile played */
    uint64_t rack_seed;
    uint8_t type;           /* KB_GAME_EIGHT_BALL or KB_GAME_NINE_BALL */
    uint8_t breaker;        /* player who breaks, 0 or 1 */
    uint32_t count;
    kb_game_record_shot shots[KB_GAME_RECORD_MAX_SHOTS];
} kb_game_record;

/* The world and rules state after a shot, as one 64-bit identity. */
uint64_t kb_game_record_state_hash(const kb_physics_world *world, const kb_pool_state *state);

bool kb_game_record_begin(kb_game_record *record, kb_game_type type, uint64_t rack_seed, uint8_t breaker,
                          const kb_physics_profile *profile);
bool kb_game_record_add(kb_game_record *record, const kb_game_record_shot *shot);
/* True once the last recorded shot ended the game. */
bool kb_game_record_finished(const kb_game_record *record);

size_t kb_game_record_encoded_size(const kb_game_record *record);
bool kb_game_record_encode(const kb_game_record *record, uint8_t *dst, size_t capacity, size_t *written);
bool kb_game_record_decode(const uint8_t *src, size_t size, kb_game_record *out);
/* True when the bytes start with the game-record magic. */
bool kb_game_record_is_encoded(const uint8_t *src, size_t size);

/* Sets up the opening rack of a record, exactly as the session does. */
bool kb_game_record_rack(const kb_game_record *record, const kb_physics_profile *profile, kb_physics_world *world,
                         kb_pool_state *state);
/* Plays one recorded shot on world/state and checks its result. */
bool kb_game_record_play_shot(const kb_game_record_shot *shot, kb_physics_world *world, kb_pool_state *state);
/* Replays the whole record with profile (whose hash must match) and checks
 * every shot.  On failure *failed is the shot index, or UINT32_MAX when the
 * record or profile was rejected before the first shot. */
bool kb_game_record_verify(const kb_game_record *record, const kb_physics_profile *profile,
                           kb_physics_world *out_world, kb_pool_state *out_state, uint32_t *failed);

#endif
