#ifndef KB_CHALLENGE_H
#define KB_CHALLENGE_H

/* Trick-shot challenges: a fixed layout, balls to pocket and a shot par. */

#include "kb_physics.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct kb_challenge_ball {
    uint8_t id;
    float x, y;
} kb_challenge_ball;

typedef struct kb_challenge {
    const char *name;
    const char *goal;
    const char *hint;
    uint16_t targets;     /* balls that must be pocketed */
    uint8_t par;          /* shots for three stars */
    uint8_t limit;        /* shots allowed per attempt */
    int8_t pocket;        /* required pocket for every target, or -1 */
    bool fail_on_other;   /* pocketing a non-target ball fails the attempt */
    uint8_t ball_count;
    kb_challenge_ball balls[16];
} kb_challenge;

unsigned kb_challenge_count(void);
const kb_challenge *kb_challenge_get(unsigned index);
/* Lays the challenge out on a fresh world built from `profile`. */
bool kb_challenge_setup(const kb_challenge *challenge, kb_physics_world *world, const kb_physics_profile *profile);
/* Stars for a solved attempt (1..3). */
uint8_t kb_challenge_stars(const kb_challenge *challenge, unsigned shots_used);

#endif
