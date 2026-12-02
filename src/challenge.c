#include "kb_challenge.h"

#include <math.h>
#include <stddef.h>

#define B(n) ((uint16_t)(1u << (n)))

/* Table coordinates in metres: x across (-0.635..0.635), y along the table
 * (-1.27..1.27); the rack end is +y.  Pockets 0..5 are the -y corners, the
 * side pockets and the +y corners. */
static const kb_challenge challenges[] = {
    {"Straight In", "Pot the 1 in the far corner.", "Aim through the ghost ball; medium power is plenty.", B(1), 1, 3,
     5, false, 2, {{0, 0.0f, -0.30f}, {1, 0.356f, 0.581f}}},
    {"Cut to the Corner", "Cut the 2 into the far corner.", "Thinner cuts need more power. Watch the ghost ball.", B(2), 1,
     3, 5, false, 2, {{0, 0.489f, 0.079f}, {2, 0.411f, 0.823f}}},
    {"Side Pocket", "Pot the 3 in a side pocket.", "Side pockets are narrow: hit them square.", B(3), 1, 3, -1, false, 2,
     {{0, -0.106f, 0.514f}, {3, 0.40f, 0.10f}}},
    {"Long Pot", "Pot the 4 down the full length of the table.", "Use fine aim (hold Shift or F) for long shots.",
     B(4), 1, 3, 5, false, 2, {{0, -0.371f, -0.742f}, {4, 0.478f, 0.957f}}},
    {"Combination", "Pot the 5 by playing the 1 into it.", "The 1 is the cue ball for the 5. Line them up.", B(5), 1,
     3, 4, false, 3, {{0, -0.184f, 0.368f}, {1, -0.408f, 0.815f}, {5, -0.434f, 0.868f}}},
    {"Rail Runner", "Pot the 6 along the cushion.", "Hit the 6 and the rail together, softly.", B(6), 1, 3, 5, false, 2,
     {{0, 0.48f, -0.25f}, {6, 0.6055f, 0.62f}}},
    {"Draw Back", "Pot the 1, draw back and pot the 2.", "Strike low (K) to make the cue ball come back.",
     B(1) | B(2), 2, 4, -1, false, 3, {{0, 0.0f, 0.0f}, {1, 0.279f, 0.559f}, {2, -0.279f, -0.559f}}},
    {"Kick Shot", "Pot the 7 without touching the wall of balls.", "Bounce the cue ball off a cushion first.", B(7), 2, 4,
     -1, true, 6,
     {{0, 0.0f, -0.70f}, {7, 0.30f, 0.95f}, {9, -0.10f, 0.10f}, {10, 0.0f, 0.10f}, {11, 0.10f, 0.10f}, {12, 0.20f, 0.10f}}},
    {"Two in Two", "Pot both balls in two shots.", "Think about where the cue ball stops.", B(1) | B(2), 2, 3, -1, false,
     3, {{0, 0.0f, 0.0f}, {1, -0.38f, 0.92f}, {2, 0.40f, -0.90f}}},
    {"Clear Three", "Pot all three balls.", "Plan the order before the first shot.", B(3) | B(4) | B(5), 3, 5, -1, false,
     4, {{0, 0.0f, -0.6f}, {3, -0.45f, 0.35f}, {4, 0.30f, 0.85f}, {5, 0.46f, -0.25f}}},
    {"Nine-Ball Finish", "Run the 7, 8 and 9.", "Leave yourself an angle on the next ball.", B(7) | B(8) | B(9), 3, 4,
     -1, false, 4, {{0, -0.2f, -0.4f}, {7, -0.42f, 0.20f}, {8, 0.30f, 0.70f}, {9, 0.45f, -0.80f}}},
    {"Run Five", "Pot all five balls.", "Stay below the balls you are playing toward.",
     B(1) | B(2) | B(3) | B(4) | B(5), 5, 8, -1, false, 6,
     {{0, 0.0f, -0.5f}, {1, -0.42f, -0.95f}, {2, 0.45f, -0.20f}, {3, -0.40f, 0.25f}, {4, 0.40f, 0.95f}, {5, -0.30f, 0.90f}}},
};

unsigned kb_challenge_count(void) { return (unsigned)(sizeof challenges / sizeof challenges[0]); }

const kb_challenge *kb_challenge_get(unsigned index)
{
    return index < kb_challenge_count() ? &challenges[index] : NULL;
}

bool kb_challenge_setup(const kb_challenge *c, kb_physics_world *w, const kb_physics_profile *profile)
{
    if (!c || !w) return false;
    kb_physics_profile p = profile ? *profile : kb_physics_default_profile();
    kb_physics_world_init(w, &p);
    for (uint8_t i = 0; i < c->ball_count; ++i) {
        const kb_challenge_ball *b = &c->balls[i];
        if (b->id >= KB_MAX_BALLS) return false;
        kb_physics_ball_set(w, b->id, (kb_vec3){b->x, b->y, 0});
        if (b->id != 0) {
            /* Numbers face up so the layout reads at a glance. */
            w->balls[b->id].orientation = (kb_quat){0.0, -0.70710678, 0.0, 0.70710678};
        }
    }
    return kb_physics_world_valid(w) && kb_physics_world_nonoverlapping(w, 0.0);
}

uint8_t kb_challenge_stars(const kb_challenge *c, unsigned shots)
{
    if (!c || shots == 0) return 0;
    if (shots <= c->par) return 3;
    if (shots <= (unsigned)c->par + 1u) return 2;
    return 1;
}
