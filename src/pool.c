#include "kb_pool.h"

#include "kb_table.h"

#include "kb_detmath.h"
#include <math.h>
#include <string.h>

#define BIT(n) ((uint16_t)(UINT16_C(1) << (n)))
#define SOLIDS_MASK ((uint16_t)0x00feu)  /* balls 1-7 */
#define STRIPES_MASK ((uint16_t)0xfe00u) /* balls 9-15 */
#define OBJECT_MASK ((uint16_t)0xfffeu)

static unsigned popcount16(uint16_t v)
{
    unsigned n = 0;
    while (v) {
        v &= (uint16_t)(v - 1u);
        ++n;
    }
    return n;
}

static uint64_t mix64(uint64_t *state)
{
    uint64_t z = (*state += UINT64_C(0x9e3779b97f4a7c15));
    z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
    return z ^ (z >> 31);
}

static void shuffle(uint8_t *v, unsigned n, uint64_t *rng)
{
    for (unsigned i = n; i > 1; --i) {
        unsigned j = (unsigned)(mix64(rng) % i);
        uint8_t t = v[i - 1];
        v[i - 1] = v[j];
        v[j] = t;
    }
}

static void orient_numbers(kb_physics_world *w, uint64_t *rng);
static void settle_rack(kb_physics_world *w, uint64_t seed, uint8_t apex);

kb_group kb_pool_ball_group(uint8_t ball)
{
    if (ball >= 1 && ball <= 7) return KB_GROUP_SOLIDS;
    if (ball >= 9 && ball <= 15) return KB_GROUP_STRIPES;
    return KB_GROUP_OPEN;
}

static uint16_t group_mask(kb_group g)
{
    return g == KB_GROUP_SOLIDS ? SOLIDS_MASK : (g == KB_GROUP_STRIPES ? STRIPES_MASK : 0);
}

static uint16_t on_table(const kb_physics_world *w)
{
    uint16_t m = 0;
    for (uint8_t i = 1; i < KB_MAX_BALLS; ++i)
        if (w->balls[i].active && !w->balls[i].pocketed) m |= BIT(i);
    return m;
}

void kb_pool_init(kb_pool_state *s, kb_game_type type)
{
    if (!s) return;
    memset(s, 0, sizeof *s);
    s->type = type < KB_GAME_TYPE_COUNT ? type : KB_GAME_EIGHT_BALL;
    s->phase = KB_POOL_BREAK;
    s->players = s->type == KB_GAME_PRACTICE ? 1 : 2;
    s->group[0] = s->group[1] = KB_GROUP_OPEN;
    s->winner = KB_POOL_NO_PLAYER;
    s->visits[0] = 1;
}

double kb_pool_head_string_y(const kb_physics_world *w) { return -w->profile.table_half_length * 0.5; }

void kb_pool_rack(kb_physics_world *w, kb_game_type type, uint64_t seed)
{
    kb_physics_profile profile = w->profile;
    kb_physics_world_init(w, &profile);
    double r = w->profile.ball_radius;
    double dx = sqrt(3.0) * r + 0.0002, dy = 2.0 * r + 0.0002;
    double foot = w->profile.table_half_length * 0.5;
    uint64_t rng = seed ^ UINT64_C(0x6b696c6978706f6f);
    kb_physics_ball_set(w, 0, (kb_vec3){0.0, kb_pool_head_string_y(w) - 0.19, r});
    if (type == KB_GAME_NINE_BALL) {
        /* Diamond: 1 at the apex, 9 in the middle, the rest random. */
        static const int rows[5] = {1, 2, 3, 2, 1};
        uint8_t rest[7] = {2, 3, 4, 5, 6, 7, 8};
        shuffle(rest, 7, &rng);
        unsigned k = 0;
        for (int row = 0; row < 5; ++row)
            for (int col = 0; col < rows[row]; ++col) {
                uint8_t id;
                if (row == 0) id = 1;
                else if (row == 2 && col == 1) id = 9;
                else id = rest[k++];
                double x = ((double)col - (double)(rows[row] - 1) * 0.5) * dy;
                kb_physics_ball_set(w, id, (kb_vec3){x, foot + (double)row * dx, r});
            }
        for (uint8_t id = 10; id < KB_MAX_BALLS; ++id) {
            w->balls[id].active = false;
            w->balls[id].pocketed = false;
        }
        orient_numbers(w, &rng);
        settle_rack(w, seed, 1);
        return;
    }
    /* Triangle: 8 in the centre, a solid and a stripe on the back corners. */
    uint8_t slots[15];
    uint8_t solids[7] = {1, 2, 3, 4, 5, 6, 7}, stripes[7] = {9, 10, 11, 12, 13, 14, 15};
    shuffle(solids, 7, &rng);
    shuffle(stripes, 7, &rng);
    bool solid_left = (mix64(&rng) & 1u) != 0;
    slots[4] = 8;
    slots[10] = solid_left ? solids[6] : stripes[6];
    slots[14] = solid_left ? stripes[6] : solids[6];
    uint8_t rest[12];
    for (int i = 0; i < 6; ++i) {
        rest[i] = solids[i];
        rest[6 + i] = stripes[i];
    }
    shuffle(rest, 12, &rng);
    unsigned k = 0;
    for (unsigned i = 0; i < 15; ++i)
        if (i != 4 && i != 10 && i != 14) slots[i] = rest[k++];
    unsigned slot = 0;
    for (int row = 0; row < 5; ++row)
        for (int col = 0; col <= row; ++col) {
            double x = ((double)col - (double)row * 0.5) * dy;
            kb_physics_ball_set(w, slots[slot++], (kb_vec3){x, foot + (double)row * dx, r});
        }
    orient_numbers(w, &rng);
    settle_rack(w, seed, slots[0]);
}

/* A real rack is never a perfect lattice: every ball except the apex sits a
 * little off its ideal spot, so each break plays out differently.  The
 * offsets stay below half the 0.2 mm racking gap, so balls never overlap. */
static void settle_rack(kb_physics_world *w, uint64_t seed, uint8_t apex)
{
    uint64_t rng = seed ^ UINT64_C(0x7261636b2d6a6974);
    const double reach = 0.00009;
    for (uint8_t i = 1; i < KB_MAX_BALLS; ++i) {
        if (!w->balls[i].active || i == apex) continue;
        double angle = (double)(mix64(&rng) >> 11) * (6.283185307179586 / 9007199254740992.0);
        double distance = (double)(mix64(&rng) >> 11) * (reach / 9007199254740992.0);
        w->balls[i].position.x += distance * kb_det_cos(angle);
        w->balls[i].position.y += distance * kb_det_sin(angle);
    }
}

/* Turns each ball so its number faces roughly upward with a random twist,
 * which reads better from the usual camera heights. */
static void orient_numbers(kb_physics_world *w, uint64_t *rng)
{
    for (uint8_t i = 1; i < KB_MAX_BALLS; ++i) {
        if (!w->balls[i].active) continue;
        double yaw = (double)(mix64(rng) % 6284u) / 1000.0;
        double tilt = -1.5707963 + ((double)(mix64(rng) % 1000u) / 1000.0 - 0.5) * 0.7;
        double cz = kb_det_cos(yaw * 0.5), sz = kb_det_sin(yaw * 0.5), cy = kb_det_cos(tilt * 0.5), sy = kb_det_sin(tilt * 0.5);
        /* q = qz(yaw) * qy(tilt) */
        w->balls[i].orientation = (kb_quat){-sz * sy, cz * sy, sz * cy, cz * cy};
    }
}

static uint8_t lowest_ball(uint16_t mask)
{
    for (uint8_t i = 1; i < KB_MAX_BALLS; ++i)
        if (mask & BIT(i)) return i;
    return KB_POOL_NO_BALL;
}

unsigned kb_pool_group_remaining(const kb_physics_world *w, kb_group g)
{
    return popcount16((uint16_t)(on_table(w) & group_mask(g)));
}

uint16_t kb_pool_legal_targets(const kb_pool_state *s, const kb_physics_world *w)
{
    uint16_t table = on_table(w);
    if (!s || s->phase == KB_POOL_GAME_OVER) return 0;
    switch (s->type) {
    case KB_GAME_NINE_BALL: {
        uint8_t low = lowest_ball(table);
        return (uint16_t)(low == KB_POOL_NO_BALL ? 0 : BIT(low));
    }
    case KB_GAME_PRACTICE:
        return table;
    case KB_GAME_EIGHT_BALL:
    default: {
        if (s->phase == KB_POOL_BREAK) return table;
        kb_group g = s->group[s->player];
        if (g == KB_GROUP_OPEN) {
            uint16_t m = (uint16_t)(table & (SOLIDS_MASK | STRIPES_MASK));
            return m ? m : (uint16_t)(table & BIT(8));
        }
        uint16_t own = (uint16_t)(table & group_mask(g));
        return own ? own : (uint16_t)(table & BIT(8));
    }
    }
}

bool kb_pool_on_eight(const kb_pool_state *s, const kb_physics_world *w)
{
    return s && s->type == KB_GAME_EIGHT_BALL && s->phase != KB_POOL_BREAK &&
           kb_pool_legal_targets(s, w) == BIT(8);
}

void kb_pool_shot_begin(kb_pool_shot *shot, const kb_pool_state *s, const kb_physics_world *w, uint8_t called)
{
    memset(shot, 0, sizeof *shot);
    shot->shooter = s->player;
    shot->is_break = s->phase == KB_POOL_BREAK;
    shot->called_pocket = called;
    shot->first_pocketed = KB_POOL_NO_BALL;
    memset(shot->pocket_of, KB_POOL_NO_POCKET, sizeof shot->pocket_of);
    shot->legal_targets = kb_pool_legal_targets(s, w);
    shot->on_eight = kb_pool_on_eight(s, w);
}

void kb_pool_shot_record(kb_pool_shot *shot, const kb_physics_world *w)
{
    for (uint32_t i = 0; i < w->event_count; ++i) {
        const kb_physics_event *e = &w->events[i];
        switch (e->kind) {
        case KB_EVENT_BALL_BALL:
            if (shot->first_hit == 0 && (e->ball_a == 0 || e->ball_b == 0))
                shot->first_hit = e->ball_a == 0 ? e->ball_b : e->ball_a;
            if (shot->contacts < UINT16_MAX) ++shot->contacts;
            break;
        case KB_EVENT_CUSHION:
            if (e->ball_a < KB_MAX_BALLS && e->ball_a != 0) shot->rail_balls |= BIT(e->ball_a);
            if (shot->first_hit != 0) shot->rail_after_contact = true;
            else if (e->ball_a == 0 && shot->cue_cushions_before_contact < UINT16_MAX)
                ++shot->cue_cushions_before_contact;
            break;
        case KB_EVENT_POCKET:
            if (e->ball_a == 0) {
                shot->cue_pocketed = true;
            } else if (e->ball_a < KB_MAX_BALLS) {
                shot->pocketed |= BIT(e->ball_a);
                shot->pocket_of[e->ball_a] = e->ball_b;
                if (shot->first_pocketed == KB_POOL_NO_BALL) shot->first_pocketed = e->ball_a;
            }
            break;
        case KB_EVENT_EXHAUSTED:
        default:
            break;
        }
    }
}

static kb_pool_foul basic_foul(const kb_pool_shot *shot)
{
    if (shot->first_hit == 0) return shot->cue_pocketed ? KB_POOL_FOUL_SCRATCH : KB_POOL_FOUL_NO_CONTACT;
    if (!(shot->legal_targets & BIT(shot->first_hit))) return KB_POOL_FOUL_WRONG_BALL;
    if (shot->cue_pocketed) return KB_POOL_FOUL_SCRATCH;
    if (!shot->rail_after_contact && !shot->pocketed) return KB_POOL_FOUL_NO_RAIL;
    return KB_POOL_FOUL_NONE;
}

static bool illegal_break(const kb_pool_shot *shot)
{
    return shot->is_break && shot->pocketed == 0 && popcount16(shot->rail_balls) < 4;
}

static void end_game(kb_pool_state *s, kb_pool_result *r, uint8_t winner, kb_pool_event ev)
{
    r->game_over = true;
    r->winner = winner;
    r->event = ev;
    r->continue_turn = false;
    r->ball_in_hand = false;
    s->winner = winner;
    s->phase = KB_POOL_GAME_OVER;
}

static void resolve_eight(kb_pool_state *s, const kb_pool_shot *shot, kb_pool_result *r)
{
    uint8_t me = shot->shooter, other = (uint8_t)(1u - me);
    bool eight_down = (shot->pocketed & BIT(8)) != 0;
    if (shot->is_break) {
        if (r->foul == KB_POOL_FOUL_NONE && illegal_break(shot)) r->foul = KB_POOL_FOUL_ILLEGAL_BREAK;
        if (eight_down) {
            r->respot_ball = 8;
            r->event = KB_POOL_EVENT_EIGHT_RESPOTTED;
        }
        uint16_t counted = (uint16_t)(shot->pocketed & ~BIT(8));
        if (r->foul != KB_POOL_FOUL_NONE) {
            r->ball_in_hand = true;
            r->kitchen = true;
        } else {
            r->legal = true;
            r->scored = counted;
            r->continue_turn = counted != 0;
        }
        return;
    }
    if (eight_down) {
        if (!shot->on_eight)
            end_game(s, r, other, KB_POOL_EVENT_LOSS_EARLY_EIGHT);
        else if (r->foul != KB_POOL_FOUL_NONE)
            end_game(s, r, other, KB_POOL_EVENT_LOSS_EIGHT_FOUL);
        else if (shot->called_pocket != KB_POOL_NO_POCKET && shot->pocket_of[8] != shot->called_pocket)
            end_game(s, r, other, KB_POOL_EVENT_LOSS_EIGHT_WRONG_POCKET);
        else {
            r->legal = true;
            r->scored = BIT(8);
            end_game(s, r, me, KB_POOL_EVENT_WIN_EIGHT);
        }
        return;
    }
    if (r->foul != KB_POOL_FOUL_NONE) {
        r->ball_in_hand = true;
        return;
    }
    r->legal = true;
    kb_group g = s->group[me];
    if (g == KB_GROUP_OPEN) {
        uint16_t solids = (uint16_t)(shot->pocketed & SOLIDS_MASK), stripes = (uint16_t)(shot->pocketed & STRIPES_MASK);
        if (solids || stripes) {
            kb_group pick = solids && stripes ? kb_pool_ball_group(shot->first_pocketed)
                                              : (solids ? KB_GROUP_SOLIDS : KB_GROUP_STRIPES);
            s->group[me] = pick;
            s->group[other] = pick == KB_GROUP_SOLIDS ? KB_GROUP_STRIPES : KB_GROUP_SOLIDS;
            r->assigned = pick;
            r->event = KB_POOL_EVENT_GROUP_ASSIGNED;
            r->scored = (uint16_t)(shot->pocketed & group_mask(pick));
            r->continue_turn = true;
        }
        return;
    }
    r->scored = (uint16_t)(shot->pocketed & group_mask(g));
    r->continue_turn = r->scored != 0;
}

static void resolve_nine(kb_pool_state *s, const kb_pool_shot *shot, kb_pool_result *r)
{
    uint8_t me = shot->shooter, other = (uint8_t)(1u - me);
    bool nine_down = (shot->pocketed & BIT(9)) != 0;
    if (r->foul == KB_POOL_FOUL_NONE && illegal_break(shot)) r->foul = KB_POOL_FOUL_ILLEGAL_BREAK;
    if (r->foul != KB_POOL_FOUL_NONE) {
        if (nine_down) {
            r->respot_ball = 9;
            r->event = KB_POOL_EVENT_NINE_RESPOTTED;
        }
        if (s->fouls[me] < UINT8_MAX) ++s->fouls[me];
        if (s->fouls[me] >= 3) {
            end_game(s, r, other, KB_POOL_EVENT_LOSS_THREE_FOULS);
            return;
        }
        r->ball_in_hand = true;
        return;
    }
    s->fouls[me] = 0;
    r->legal = true;
    r->scored = shot->pocketed;
    if (nine_down) {
        end_game(s, r, me, shot->is_break ? KB_POOL_EVENT_WIN_BREAK_NINE : KB_POOL_EVENT_WIN_NINE);
        return;
    }
    r->continue_turn = shot->pocketed != 0;
}

static void resolve_practice(kb_pool_state *s, const kb_pool_shot *shot, kb_pool_result *r)
{
    (void)s;
    r->legal = !shot->cue_pocketed;
    r->foul = shot->cue_pocketed ? KB_POOL_FOUL_SCRATCH : KB_POOL_FOUL_NONE;
    r->scored = shot->pocketed;
    r->continue_turn = true;
    r->ball_in_hand = shot->cue_pocketed;
}

bool kb_pool_resolve(kb_pool_state *s, const kb_pool_shot *shot, kb_pool_result *r)
{
    if (!s || !shot || !r || s->phase == KB_POOL_GAME_OVER) return false;
    memset(r, 0, sizeof *r);
    r->winner = KB_POOL_NO_PLAYER;
    r->respot_ball = KB_POOL_NO_BALL;
    r->assigned = KB_GROUP_OPEN;
    r->foul = s->type == KB_GAME_PRACTICE ? KB_POOL_FOUL_NONE : basic_foul(shot);
    if (s->type == KB_GAME_NINE_BALL) resolve_nine(s, shot, r);
    else if (s->type == KB_GAME_PRACTICE) resolve_practice(s, shot, r);
    else resolve_eight(s, shot, r);

    uint16_t down = shot->pocketed;
    if (r->respot_ball != KB_POOL_NO_BALL) down = (uint16_t)(down & ~BIT(r->respot_ball));
    s->pocketed |= down;
    ++s->shot_number;
    if (r->game_over) return true;
    if (s->type == KB_GAME_PRACTICE && (s->pocketed & OBJECT_MASK) == OBJECT_MASK) {
        end_game(s, r, 0, KB_POOL_EVENT_RACK_CLEARED);
        return true;
    }
    if (!r->continue_turn && s->players > 1) {
        s->player = (uint8_t)(1u - s->player);
        if (s->visits[s->player] < UINT32_MAX) ++s->visits[s->player];
    }
    s->kitchen = r->ball_in_hand && r->kitchen;
    s->phase = r->ball_in_hand ? KB_POOL_BALL_IN_HAND : KB_POOL_AIM;
    return true;
}

bool kb_pool_cue_placement_valid(const kb_physics_world *w, bool kitchen, double x, double y)
{
    double xy[KB_BALL_COUNT][2] = {{0}};
    uint16_t mask = 0;
    if (!w || !isfinite(x) || !isfinite(y)) return false;
    if (kitchen && y > kb_pool_head_string_y(w)) return false;
    for (unsigned i = 1; i < KB_BALL_COUNT; ++i)
        if (w->balls[i].active && !w->balls[i].pocketed) {
            xy[i][0] = w->balls[i].position.x;
            xy[i][1] = w->balls[i].position.y;
            mask |= BIT(i);
        }
    return kb_ball_in_hand_position_valid(x, y, w->profile.ball_radius, w->profile.table_half_width,
                                          w->profile.table_half_length, xy, mask);
}

bool kb_pool_find_placement(const kb_physics_world *w, bool kitchen, double x, double y, double *ox, double *oy)
{
    const double step = 0.012;
    for (int ring = 0; ring < 120; ++ring) {
        int n = ring == 0 ? 1 : ring * 8;
        for (int k = 0; k < n; ++k) {
            double a = 2.0 * 3.14159265358979323846 * (double)k / (double)n;
            double px = x + kb_det_cos(a) * step * ring, py = y + kb_det_sin(a) * step * ring;
            if (kb_pool_cue_placement_valid(w, kitchen, px, py)) {
                *ox = px;
                *oy = py;
                return true;
            }
        }
    }
    return false;
}

static bool spot_free(const kb_physics_world *w, uint8_t ball, double x, double y)
{
    double min = 2.0 * w->profile.ball_radius + 0.0005;
    for (uint8_t i = 0; i < KB_MAX_BALLS; ++i) {
        if (i == ball || !w->balls[i].active || w->balls[i].pocketed) continue;
        double dx = w->balls[i].position.x - x, dy = w->balls[i].position.y - y;
        if (dx * dx + dy * dy < min * min) return false;
    }
    return true;
}

bool kb_pool_spot_ball(kb_physics_world *w, uint8_t ball)
{
    if (!w || ball == 0 || ball >= KB_MAX_BALLS) return false;
    double r = w->profile.ball_radius, foot = w->profile.table_half_length * 0.5;
    double limit = w->profile.table_half_length - r - 0.01;
    for (int dir = 0; dir < 2; ++dir)
        for (double y = foot; dir ? y > -limit : y < limit; y += dir ? -0.004 : 0.004)
            if (spot_free(w, ball, 0.0, y)) {
                kb_physics_ball_set(w, ball, (kb_vec3){0.0, y, r});
                return true;
            }
    return false;
}

const char *kb_pool_foul_text(kb_pool_foul f)
{
    switch (f) {
    case KB_POOL_FOUL_NO_CONTACT: return "Foul: no ball hit";
    case KB_POOL_FOUL_WRONG_BALL: return "Foul: wrong ball first";
    case KB_POOL_FOUL_NO_RAIL: return "Foul: no rail after contact";
    case KB_POOL_FOUL_SCRATCH: return "Foul: scratch";
    case KB_POOL_FOUL_ILLEGAL_BREAK: return "Foul: illegal break";
    case KB_POOL_FOUL_NONE:
    default: return "";
    }
}

const char *kb_pool_game_name(kb_game_type t)
{
    switch (t) {
    case KB_GAME_NINE_BALL: return "9-Ball";
    case KB_GAME_PRACTICE: return "Practice";
    case KB_GAME_EIGHT_BALL:
    default: return "8-Ball";
    }
}
