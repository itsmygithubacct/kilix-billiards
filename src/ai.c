#include "kb_ai.h"

#include "kb_aim.h"
#include "kb_table.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265358979323846
#define MAX_SIM_TICKS (KB_PHYSICS_HZ * 30u)

typedef struct level_tuning {
    int geometric_keep;  /* candidate pots kept before simulation */
    int variants;        /* power/spin variants per pot */
    bool position;       /* score the leave */
    bool safeties;       /* consider defensive shots */
    bool refine;         /* adjust aim of the best shots */
    double aim_sigma;    /* execution error, radians */
    double power_sigma;
    double spin_sigma;
} level_tuning;

static const level_tuning tuning[KB_AI_LEVEL_COUNT] = {
    {5, 1, false, false, false, 0.0200, 0.12, 0.20},
    {8, 2, true, false, false, 0.0095, 0.07, 0.10},
    {10, 3, true, true, true, 0.0042, 0.04, 0.05},
    {14, 4, true, true, true, 0.0016, 0.02, 0.02},
};

const char *kb_ai_level_name(kb_ai_level level)
{
    static const char *names[KB_AI_LEVEL_COUNT] = {"Rookie", "Amateur", "Pro", "Master"};
    return level < KB_AI_LEVEL_COUNT ? names[level] : "CPU";
}

static uint64_t next_u64(uint64_t *s)
{
    uint64_t z = (*s += UINT64_C(0x9e3779b97f4a7c15));
    z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
    return z ^ (z >> 31);
}

static double uniform(uint64_t *s) { return (double)(next_u64(s) >> 11) * (1.0 / 9007199254740992.0); }

static double gaussian(uint64_t *s)
{
    double u = uniform(s), v = uniform(s);
    if (u < 1e-12) u = 1e-12;
    return sqrt(-2.0 * log(u)) * cos(2.0 * PI * v);
}

static unsigned bits(uint16_t v)
{
    unsigned n = 0;
    for (; v; v &= (uint16_t)(v - 1u)) ++n;
    return n;
}

static double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

bool kb_ai_simulate(kb_physics_world *w, kb_pool_state *state, const kb_ai_shot *shot, uint8_t called,
                    kb_pool_result *result, kb_pool_shot *record)
{
    kb_pool_shot local;
    kb_pool_shot *rec = record ? record : &local;
    if (shot->place_cue) kb_physics_ball_set(w, 0, (kb_vec3){shot->cue_x, shot->cue_y, w->profile.ball_radius});
    kb_pool_shot_begin(rec, state, w, called);
    bool (*hit)(kb_physics_world *, double, double, double, double, double) =
        rec->is_break ? kb_strike_break : kb_strike;
    if (!hit(w, shot->angle, clampd(shot->power, 0.02, 1.0), shot->tip_x, shot->tip_y, shot->elevation))
        return false;
    for (uint32_t tick = 0; tick < MAX_SIM_TICKS; ++tick) {
        if (!kb_physics_step(w)) return false;
        kb_pool_shot_record(rec, w);
        if (kb_physics_all_sleeping(w)) break;
    }
    return kb_pool_resolve(state, rec, result);
}

/* Pocket aim point: the pocket centre, nudged into the opening for the
 * side pockets so balls are sent through the mouth. */
static void pocket_point(const kb_physics_profile *p, int pocket, double out[2])
{
    double x = 0, y = 0;
    (void)kb_table_pocket_center((uint8_t)pocket, p->table_half_width, p->table_half_length, &x, &y);
    out[0] = x;
    out[1] = y;
}

typedef struct pot_line {
    uint8_t ball;
    int pocket;
    double angle;     /* cue direction */
    double cut;       /* radians */
    double cue_dist, obj_dist;
    double ease;
} pot_line;

/* Geometric pot from cue position (cx, cy) on ball t into pocket p. */
static bool pot_geometry(const kb_physics_world *w, double cx, double cy, uint8_t t, int p, pot_line *out)
{
    const kb_physics_profile *pr = &w->profile;
    double r = pr->ball_radius;
    double P[2], T[2] = {w->balls[t].position.x, w->balls[t].position.y};
    pocket_point(pr, p, P);
    double ux = P[0] - T[0], uy = P[1] - T[1], od = sqrt(ux * ux + uy * uy);
    if (od < 1e-6) return false;
    ux /= od;
    uy /= od;
    bool side = p == KB_POCKET_SIDE_LEFT || p == KB_POCKET_SIDE_RIGHT;
    if (side && fabs(ux) < 0.42) return false; /* too steep for a side pocket */
    double from[2] = {T[0], T[1]}, dir[2] = {ux, uy};
    uint8_t blocker = 0;
    if (kb_aim_sweep(w, from, dir, od - r, (uint16_t)((1u << t) | 1u), &blocker) >= 0) return false;
    double G[2] = {T[0] - ux * 2.0 * r, T[1] - uy * 2.0 * r};
    if (fabs(G[0]) > pr->table_half_width - r * 0.9 || fabs(G[1]) > pr->table_half_length - r * 0.9) return false;
    double vx = G[0] - cx, vy = G[1] - cy, cd = sqrt(vx * vx + vy * vy);
    if (cd < 1e-4) return false;
    vx /= cd;
    vy /= cd;
    double cosc = clampd(vx * ux + vy * uy, -1, 1);
    double cut = acos(cosc);
    if (cut > 1.36) return false;
    double cfrom[2] = {cx, cy}, cdir[2] = {vx, vy};
    if (kb_aim_sweep(w, cfrom, cdir, cd - 1e-4, (uint16_t)((1u << t) | 1u), &blocker) >= 0) return false;
    out->ball = t;
    out->pocket = p;
    out->angle = atan2(vy, vx);
    out->cut = cut;
    out->cue_dist = cd;
    out->obj_dist = od;
    double c = cos(cut);
    out->ease = c * c * c / (1.0 + 0.55 * cd + 1.1 * od) * (side ? 0.8 : 1.0);
    return true;
}

static int enumerate_pots(const kb_pool_state *s, const kb_physics_world *w, double cx, double cy, pot_line *lines,
                          int cap)
{
    uint16_t legal = kb_pool_legal_targets(s, w);
    int n = 0;
    for (uint8_t t = 1; t < KB_MAX_BALLS; ++t) {
        if (!(legal & (1u << t))) continue;
        for (int p = 0; p < (int)KB_POCKET_COUNT && n < cap; ++p)
            if (pot_geometry(w, cx, cy, t, p, &lines[n])) ++n;
    }
    return n;
}

static double best_ease(const kb_pool_state *s, const kb_physics_world *w)
{
    pot_line lines[96];
    if (!w->balls[0].active || w->balls[0].pocketed) return 0;
    int n = enumerate_pots(s, w, w->balls[0].position.x, w->balls[0].position.y, lines, 96);
    double best = 0;
    for (int i = 0; i < n; ++i)
        if (lines[i].ease > best) best = lines[i].ease;
    return best;
}

static int compare_candidates(const void *a, const void *b)
{
    double x = ((const kb_ai_candidate *)a)->geometric, y = ((const kb_ai_candidate *)b)->geometric;
    return x < y ? 1 : (x > y ? -1 : 0);
}

static void add_candidate(kb_ai *ai, kb_ai_shot shot, double geometric)
{
    if (ai->count >= KB_AI_MAX_CANDIDATES) return;
    ai->candidates[ai->count].shot = shot;
    ai->candidates[ai->count].geometric = geometric;
    ++ai->count;
}

static double base_power(const pot_line *l)
{
    double c = cos(l->cut);
    if (c < 0.25) c = 0.25;
    return clampd(0.16 + 0.17 * l->cue_dist + 0.24 * l->obj_dist / c, 0.14, 0.88);
}

static void add_pot_variants(kb_ai *ai, const pot_line *l, bool place, double px, double py)
{
    const level_tuning *tu = &tuning[ai->level];
    static const double spin_y[4] = {0.0, 0.45, -0.5, -0.15};
    static const double power_scale[4] = {1.0, 1.15, 1.25, 0.9};
    for (int v = 0; v < tu->variants; ++v) {
        kb_ai_shot shot = {0};
        shot.angle = l->angle;
        shot.power = clampd(base_power(l) * power_scale[v], 0.1, 0.95);
        shot.tip_y = spin_y[v];
        shot.target = l->ball;
        shot.pocket = l->pocket;
        shot.place_cue = place;
        shot.cue_x = px;
        shot.cue_y = py;
        add_candidate(ai, shot, l->ease - 0.0001 * v);
    }
}

static void plan_break(kb_ai *ai)
{
    const kb_physics_world *w = &ai->world;
    /* Apex ball: the rack ball closest to the cue ball. */
    uint8_t apex = 1;
    double best = 1e9;
    for (uint8_t i = 1; i < KB_MAX_BALLS; ++i) {
        const kb_ball *b = &w->balls[i];
        if (!b->active || b->pocketed) continue;
        if (b->position.y < best) {
            best = b->position.y;
            apex = i;
        }
    }
    int tries = ai->level >= KB_AI_PRO ? 5 : 1;
    double head = kb_pool_head_string_y(w);
    for (int k = 0; k < tries; ++k) {
        kb_ai_shot shot = {0};
        double x = k == 0 ? 0.0 : (k % 2 ? 1.0 : -1.0) * 0.12 * (double)((k + 1) / 2);
        double y = head - 0.12;
        shot.place_cue = true;
        shot.cue_x = x;
        shot.cue_y = y;
        double tx = w->balls[apex].position.x, ty = w->balls[apex].position.y;
        shot.angle = atan2(ty - y, tx - x);
        shot.power = 0.95;
        shot.tip_y = -0.1;
        shot.target = apex;
        shot.pocket = -1;
        add_candidate(ai, shot, 1.0 - 0.01 * k);
    }
}

static void plan_ball_in_hand(kb_ai *ai)
{
    const kb_physics_world *w = &ai->world;
    const kb_physics_profile *pr = &w->profile;
    uint16_t legal = kb_pool_legal_targets(&ai->state, w);
    int n = 0;
    static const double dists[3] = {0.22, 0.38, 0.6};
    static const double offsets[3] = {0.0, 0.26, -0.26};
    for (uint8_t t = 1; t < KB_MAX_BALLS && n < KB_AI_MAX_CANDIDATES; ++t) {
        if (!(legal & (1u << t))) continue;
        for (int p = 0; p < (int)KB_POCKET_COUNT; ++p) {
            double P[2];
            pocket_point(pr, p, P);
            double T[2] = {w->balls[t].position.x, w->balls[t].position.y};
            double ux = P[0] - T[0], uy = P[1] - T[1], l = sqrt(ux * ux + uy * uy);
            if (l < 1e-6) continue;
            ux /= l;
            uy /= l;
            for (int di = 0; di < 3; ++di)
                for (int oi = 0; oi < 3 && n < KB_AI_MAX_CANDIDATES; ++oi) {
                    double a = atan2(uy, ux) + PI + offsets[oi];
                    double cx = T[0] - ux * 2.0 * pr->ball_radius + cos(a) * dists[di];
                    double cy = T[1] - uy * 2.0 * pr->ball_radius + sin(a) * dists[di];
                    if (!kb_pool_cue_placement_valid(w, ai->state.kitchen, cx, cy)) continue;
                    pot_line line;
                    if (!pot_geometry(w, cx, cy, t, p, &line)) continue;
                    line.ease *= oi ? 0.93 : 1.0;
                    add_pot_variants(ai, &line, true, cx, cy);
                    ++n;
                }
        }
    }
    if (ai->count == 0) {
        /* Nothing pottable: place near the table centre and play safe. */
        double cx = 0, cy = ai->state.kitchen ? kb_pool_head_string_y(w) - 0.2 : 0;
        if (kb_pool_find_placement(w, ai->state.kitchen, cx, cy, &cx, &cy)) {
            ai->world.balls[0].position.x = cx;
            ai->world.balls[0].position.y = cy;
            ai->world.balls[0].active = true;
            ai->world.balls[0].pocketed = false;
            ai->ball_in_hand = true;
        }
    }
}

static void plan_safeties(kb_ai *ai, bool kicks, bool light)
{
    const kb_physics_world *w = &ai->world;
    uint16_t legal = kb_pool_legal_targets(&ai->state, w);
    double cx = w->balls[0].position.x, cy = w->balls[0].position.y;
    double r = w->profile.ball_radius;
    for (uint8_t t = 1; t < KB_MAX_BALLS; ++t) {
        if (!(legal & (1u << t))) continue;
        double dx = w->balls[t].position.x - cx, dy = w->balls[t].position.y - cy, d = sqrt(dx * dx + dy * dy);
        if (d < 1e-6) continue;
        double base = atan2(dy, dx);
        static const double thin[3] = {0.0, 0.8, -0.8};
        for (int k = 0; k < (light ? 1 : 3); ++k) {
            double off = asin(clampd(thin[k] * 2.0 * r / d, -1, 1));
            for (int pw = light ? 1 : 0; pw < 2; ++pw) {
                kb_ai_shot shot = {0};
                shot.angle = base + off;
                shot.power = pw ? 0.42 : 0.24;
                shot.target = t;
                shot.pocket = -1;
                shot.safety = true;
                if (ai->ball_in_hand) {
                    shot.place_cue = true;
                    shot.cue_x = cx;
                    shot.cue_y = cy;
                }
                add_candidate(ai, shot, 0.0);
            }
        }
    }
    if (kicks) {
        int n = light ? 12 : 36;
        for (int k = 0; k < n; ++k) {
            kb_ai_shot shot = {0};
            shot.angle = 2.0 * PI * (double)k / (double)n;
            shot.power = 0.5;
            shot.pocket = -1;
            shot.safety = true;
            add_candidate(ai, shot, -1.0);
        }
    }
}

void kb_ai_begin(kb_ai *ai, const kb_pool_state *state, const kb_physics_world *world, kb_ai_level level,
                 uint64_t seed)
{
    memset(ai, 0, sizeof *ai);
    ai->level = level < KB_AI_LEVEL_COUNT ? level : KB_AI_AMATEUR;
    ai->rng = seed ^ UINT64_C(0x5eed5eed12345678);
    ai->state = *state;
    ai->world = *world;
    const level_tuning *tu = &tuning[ai->level];
    if (state->phase == KB_POOL_BREAK) {
        plan_break(ai);
        return;
    }
    if (state->phase == KB_POOL_BALL_IN_HAND) {
        ai->ball_in_hand = true;
        plan_ball_in_hand(ai);
    } else {
        pot_line lines[KB_AI_MAX_CANDIDATES];
        int n = enumerate_pots(state, world, world->balls[0].position.x, world->balls[0].position.y, lines,
                               KB_AI_MAX_CANDIDATES);
        for (int i = 0; i < n; ++i) add_pot_variants(ai, &lines[i], false, 0, 0);
    }
    qsort(ai->candidates, (size_t)ai->count, sizeof ai->candidates[0], compare_candidates);
    int keep = tu->geometric_keep * tu->variants;
    if (ai->count > keep) ai->count = keep;
    if (ai->count < 2) {
        plan_safeties(ai, ai->count == 0, !tu->safeties);
        ai->safeties_added = true;
    }
}

static double evaluate(kb_ai *ai, const kb_ai_shot *shot, bool *potted)
{
    kb_physics_world w = ai->world;
    kb_pool_state s = ai->state;
    kb_pool_result r;
    kb_pool_shot rec;
    uint8_t shooter = s.player;
    uint8_t called = shot->pocket >= 0 ? (uint8_t)shot->pocket : KB_POOL_NO_POCKET;
    *potted = false;
    ++ai->simulations;
    if (!kb_ai_simulate(&w, &s, shot, called, &r, &rec)) return -1e6;
    if (r.game_over) return r.winner == shooter ? 1e5 : -1e5;
    double score = 0;
    if (r.foul != KB_POOL_FOUL_NONE) score -= 600;
    if (r.continue_turn) {
        *potted = shot->target != 0 && (rec.pocketed & (1u << shot->target));
        score += 1000 + 40 * (double)bits(r.scored);
        if (tuning[ai->level].position) score += 900 * best_ease(&s, &w);
        if (s.phase == KB_POOL_GAME_OVER) score += 1e4;
    } else if (r.foul == KB_POOL_FOUL_NONE && tuning[ai->level].safeties) {
        /* Legal miss: judge the leave from the opponent's side. */
        score += 150 - 1400 * best_ease(&s, &w);
    } else if (r.foul == KB_POOL_FOUL_NONE) {
        score += 50;
    }
    /* Prefer the planned break when nothing else separates candidates. */
    if (ai->state.phase == KB_POOL_BREAK) score += 30 * (double)bits(rec.pocketed) - (rec.cue_pocketed ? 400 : 0);
    return score;
}

bool kb_ai_step(kb_ai *ai, int max_simulations)
{
    if (ai->done) return true;
    const level_tuning *tu = &tuning[ai->level];
    for (int i = 0; i < max_simulations && ai->next < ai->count; ++i) {
        kb_ai_candidate *c = &ai->candidates[ai->next++];
        bool potted = false;
        c->shot.score = evaluate(ai, &c->shot, &potted);
        if (tu->refine && !potted && !c->shot.safety && c->shot.target != 0 && ai->state.phase != KB_POOL_BREAK &&
            ai->next <= 4 * tu->variants) {
            /* Throw and cushion effects bend real shots off the ghost-ball
             * line; nudge the aim to find the angle that actually pots. */
            static const double nudges[4] = {0.004, -0.004, 0.009, -0.009};
            for (int k = 0; k < 4; ++k) {
                kb_ai_shot alt = c->shot;
                alt.angle += nudges[k];
                bool hit = false;
                double sc = evaluate(ai, &alt, &hit);
                if (hit && sc > c->shot.score) {
                    c->shot = alt;
                    c->shot.score = sc;
                    break;
                }
            }
        }
        if (!ai->have_best || c->shot.score > ai->best.score) {
            ai->best = c->shot;
            ai->have_best = true;
        }
    }
    if (ai->next >= ai->count && !ai->safeties_added && tu->safeties && ai->state.phase != KB_POOL_BREAK &&
        (!ai->have_best || ai->best.score < 1000)) {
        /* No convincing pot: look for a defensive shot as well. */
        ai->safeties_added = true;
        plan_safeties(ai, !ai->have_best || ai->best.score < -400, false);
        return false;
    }
    if (ai->next >= ai->count) {
        if (!ai->have_best) {
            /* Last resort: hit anything legal straight on. */
            kb_ai_shot shot = {0};
            uint16_t legal = kb_pool_legal_targets(&ai->state, &ai->world);
            for (uint8_t t = 1; t < KB_MAX_BALLS; ++t)
                if (legal & (1u << t)) {
                    shot.angle = atan2(ai->world.balls[t].position.y - ai->world.balls[0].position.y,
                                       ai->world.balls[t].position.x - ai->world.balls[0].position.x);
                    shot.target = t;
                    break;
                }
            shot.power = 0.4;
            shot.pocket = -1;
            ai->best = shot;
            ai->have_best = true;
        }
        if (ai->ball_in_hand && !ai->best.place_cue) {
            ai->best.place_cue = true;
            ai->best.cue_x = ai->world.balls[0].position.x;
            ai->best.cue_y = ai->world.balls[0].position.y;
        }
        ai->done = true;
    }
    return ai->done;
}

kb_ai_shot kb_ai_result(kb_ai *ai)
{
    const level_tuning *tu = &tuning[ai->level];
    kb_ai_shot shot = ai->best;
    if (ai->level == KB_AI_ROOKIE && ai->count > 1 && uniform(&ai->rng) < 0.2) {
        /* Rookies sometimes pick a worse shot than the best they saw. */
        int pick = (int)(uniform(&ai->rng) * (double)(ai->count < 4 ? ai->count : 4));
        if (ai->candidates[pick].shot.score > -500) shot = ai->candidates[pick].shot;
    }
    double aim_sigma = tu->aim_sigma;
    if (ai->state.phase == KB_POOL_BREAK) aim_sigma *= 0.5;
    shot.angle += gaussian(&ai->rng) * aim_sigma;
    shot.power = clampd(shot.power * (1.0 + gaussian(&ai->rng) * tu->power_sigma), 0.05, 1.0);
    shot.tip_x = clampd(shot.tip_x + gaussian(&ai->rng) * tu->spin_sigma, -0.6, 0.6);
    shot.tip_y = clampd(shot.tip_y + gaussian(&ai->rng) * tu->spin_sigma, -0.8, 0.8);
    return shot;
}

kb_ai_shot kb_ai_plan(const kb_pool_state *state, const kb_physics_world *world, kb_ai_level level, uint64_t seed)
{
    kb_ai *ai = malloc(sizeof *ai);
    kb_ai_shot shot = {0};
    if (!ai) return shot;
    kb_ai_begin(ai, state, world, level, seed);
    while (!kb_ai_step(ai, 64)) {
    }
    shot = kb_ai_result(ai);
    free(ai);
    return shot;
}
