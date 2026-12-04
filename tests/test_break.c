/* Break quality: a full-power 8-ball break, played from the usual spot at the
 * head of the rack over many rack seeds, must spread the rack and usually pot
 * one to three balls with the current physics profile.  The 0.2 profile is
 * measured as well, to keep the comparison honest. */
#include "kb_aim.h"
#include "kb_physics_test.h"
#include "kb_pool.h"
#include "kb_profile.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(x)                                                                                    \
    do {                                                                                            \
        if (!(x)) {                                                                                 \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x);                           \
            ++failures;                                                                             \
        }                                                                                           \
    } while (0)

#define V3_SEEDS 200u
#define V2_SEEDS 200u
#define V1_SEEDS 40u
#define MAX_TICKS (KB_PHYSICS_HZ * 30u)

typedef struct break_stats {
    unsigned breaks;
    unsigned pots_total;
    unsigned pots_hist[5]; /* 0, 1, 2, 3, 4+ */
    unsigned rail_total;   /* object balls that reached a cushion or a pocket */
    unsigned scratches, eights, legal;
    double spread_total;   /* mean distance of the object balls from their centroid */
} break_stats;

static uint64_t next(uint64_t *s)
{
    *s ^= *s << 13;
    *s ^= *s >> 7;
    *s ^= *s << 17;
    return *s;
}

static uint8_t apex_ball(const kb_physics_world *w)
{
    uint8_t apex = 1;
    for (uint8_t i = 1; i < KB_MAX_BALLS; ++i)
        if (w->balls[i].active && w->balls[i].position.y < w->balls[apex].position.y) apex = i;
    return apex;
}

/* Racks with `seed`, breaks at full power with a slight seeded aim error. */
static bool setup_break(kb_physics_world *w, const kb_physics_profile *profile, uint64_t seed)
{
    uint64_t rng = seed * UINT64_C(0x9e3779b97f4a7c15) + 1u;
    kb_physics_world_init(w, profile);
    kb_pool_rack(w, KB_GAME_EIGHT_BALL, seed);
    uint8_t apex = apex_ball(w);
    double jitter = ((double)(next(&rng) >> 11) / 9007199254740992.0 - 0.5) * 0.008;
    double angle = atan2(w->balls[apex].position.y - w->balls[0].position.y,
                         w->balls[apex].position.x - w->balls[0].position.x) + jitter;
    return kb_strike_break(w, angle, 1.0, 0, 0, 0);
}

static void run_breaks(const kb_physics_profile *profile, unsigned seeds, break_stats *st)
{
    memset(st, 0, sizeof *st);
    for (uint64_t seed = 1; seed <= seeds; ++seed) {
        kb_physics_world w;
        CHECK(setup_break(&w, profile, seed));
        uint32_t rails = 0, pots = 0;
        bool scratch = false;
        for (unsigned t = 0; t < MAX_TICKS && !kb_physics_all_sleeping(&w); ++t) {
            if (!kb_physics_step(&w)) {
                CHECK(!"physics step failed during a break");
                break;
            }
            for (uint32_t e = 0; e < w.event_count; ++e) {
                const kb_physics_event *ev = &w.events[e];
                if (ev->kind == KB_EVENT_CUSHION && ev->ball_a > 0) rails |= 1u << ev->ball_a;
                if (ev->kind == KB_EVENT_POCKET) {
                    if (ev->ball_a == 0) scratch = true;
                    else pots |= 1u << ev->ball_a;
                }
            }
        }
        CHECK(kb_physics_all_sleeping(&w));
        unsigned n = (unsigned)__builtin_popcount(pots);
        unsigned reached = (unsigned)__builtin_popcount(rails | pots);
        st->breaks++;
        st->pots_total += n;
        st->pots_hist[n < 4 ? n : 4]++;
        st->rail_total += reached;
        st->scratches += scratch;
        st->eights += (pots >> 8) & 1u;
        st->legal += n > 0 || reached >= 4;
        double mx = 0, my = 0, spread = 0;
        unsigned on = 0;
        for (unsigned i = 1; i < KB_MAX_BALLS; ++i)
            if (w.balls[i].active) {
                mx += w.balls[i].position.x;
                my += w.balls[i].position.y;
                ++on;
            }
        if (on) {
            mx /= on;
            my /= on;
            for (unsigned i = 1; i < KB_MAX_BALLS; ++i)
                if (w.balls[i].active) spread += hypot(w.balls[i].position.x - mx, w.balls[i].position.y - my);
            st->spread_total += spread / on;
        }
    }
}

static void report(const char *name, const break_stats *st)
{
    double n = st->breaks;
    printf("%s breaks=%u pots/break=%.2f pots[0,1,2,3,4+]=%u,%u,%u,%u,%u rails=%.1f spread=%.3fm "
           "scratch=%.1f%% eight=%.1f%% legal=%.1f%%\n",
           name, st->breaks, st->pots_total / n, st->pots_hist[0], st->pots_hist[1], st->pots_hist[2],
           st->pots_hist[3], st->pots_hist[4], st->rail_total / n, st->spread_total / n, 100.0 * st->scratches / n,
           100.0 * st->eights / n, 100.0 * st->legal / n);
}

/* The v2 window groups several rack contacts at once; the result must still
 * not depend on the order in which contact candidates were found. */
static void check_order_independence(void)
{
    kb_physics_profile p = kb_physics_profile_v2();
    for (uint64_t seed = 1; seed <= 3; ++seed) {
        kb_physics_world a, b;
        CHECK(setup_break(&a, &p, seed));
        CHECK(setup_break(&b, &p, seed));
        for (unsigned t = 0; t < KB_PHYSICS_HZ * 2u; ++t) {
            CHECK(kb_physics_step(&a));
            CHECK(kb_physics_step_reverse_candidates(&b));
        }
        CHECK(kb_physics_hash(&a) == kb_physics_hash(&b));
    }
}

/* Racks stay legal: no overlaps, every rack different, the apex untouched. */
static void check_rack(void)
{
    kb_physics_profile p = kb_physics_profile_v2();
    kb_physics_world a, b;
    kb_physics_world_init(&a, &p);
    kb_physics_world_init(&b, &p);
    kb_pool_rack(&a, KB_GAME_EIGHT_BALL, 11);
    kb_pool_rack(&b, KB_GAME_EIGHT_BALL, 12);
    CHECK(kb_physics_world_nonoverlapping(&a, 0.0));
    CHECK(kb_physics_world_nonoverlapping(&b, 0.0));
    CHECK(a.balls[apex_ball(&a)].position.y == b.balls[apex_ball(&b)].position.y);
    kb_pool_rack(&b, KB_GAME_NINE_BALL, 12);
    CHECK(kb_physics_world_nonoverlapping(&b, 0.0));
}

int main(void)
{
    kb_physics_profile v1 = kb_physics_profile_v1(), v2 = kb_physics_profile_v2(), v3 = kb_physics_profile_v3();
    CHECK(kb_physics_profile_canonical_version(&v1) == 1);
    CHECK(kb_physics_profile_canonical_version(&v2) == 2);
    CHECK(kb_physics_profile_canonical_version(&v3) == 3);
    check_rack();
    check_order_independence();

    break_stats c, a, b;
    run_breaks(&v3, V3_SEEDS, &c);
    run_breaks(&v2, V2_SEEDS, &a);
    run_breaks(&v1, V1_SEEDS, &b);
    report("physics-v3", &c);
    report("physics-v2", &a);
    report("physics-v1", &b);
    double n = a.breaks;
    unsigned one_to_three = a.pots_hist[1] + a.pots_hist[2] + a.pots_hist[3];
    /* Spread: most of the rack reaches a cushion and the balls end up apart. */
    CHECK(a.rail_total / n >= 9.0);
    CHECK(a.spread_total / n >= 0.60);
    /* Potting: usually one to three balls, about one a break on average. */
    CHECK(one_to_three >= a.breaks * 55u / 100u);
    CHECK(a.pots_total / n >= 0.80 && a.pots_total / n <= 2.5);
    CHECK(a.pots_hist[4] <= a.breaks / 20u);
    /* Fair: legal, few scratches and rarely the 8. */
    CHECK(a.legal >= a.breaks * 95u / 100u);
    CHECK(a.scratches <= a.breaks * 15u / 100u);
    CHECK(a.eights <= a.breaks * 5u / 100u);
    /* The 0.2 profile is the weak break this version replaces. */
    CHECK(b.pots_total / (double)b.breaks < 0.3);
    CHECK(b.rail_total / (double)b.breaks < 7.0);
    CHECK(a.spread_total / n > b.spread_total / b.breaks + 0.2);
    /* v3 (the default) keeps v2's spread and fairness and pots more:
     * fewer dry breaks and more balls per break over the same seeds. */
    {
        double m = c.breaks;
        CHECK(c.rail_total / m >= 9.0 && c.spread_total / m >= 0.60);
        CHECK(c.pots_hist[0] * 100u <= c.breaks * 28u);
        CHECK(c.pots_hist[0] + c.breaks / 20u <= a.pots_hist[0]);
        CHECK(c.pots_total / m >= a.pots_total / n + 0.15 && c.pots_total / m <= 2.5);
        CHECK(c.pots_hist[4] <= c.breaks / 20u);
        CHECK(c.legal >= c.breaks * 95u / 100u);
        CHECK(c.scratches <= a.scratches + c.breaks / 50u);
        CHECK(c.eights <= c.breaks * 2u / 100u);
    }
    if (failures) {
        fprintf(stderr, "%d break checks failed\n", failures);
        return 1;
    }
    puts("break tests passed");
    return 0;
}
