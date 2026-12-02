/* Rules for 8-ball, 9-ball and practice, plus CPU-versus-CPU games. */
#include "kb_ai.h"
#include "kb_aim.h"
#include "kb_pool.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static int failures;
#define CHECK(x)                                                                                    \
    do {                                                                                            \
        if (!(x)) {                                                                                 \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x);                           \
            ++failures;                                                                             \
        }                                                                                           \
    } while (0)

#define B(n) ((uint16_t)(1u << (n)))

static void setup(kb_physics_world *w, kb_pool_state *s, kb_game_type type)
{
    kb_physics_profile p = kb_physics_default_profile();
    kb_physics_world_init(w, &p);
    kb_pool_rack(w, type, 42);
    kb_pool_init(s, type);
}

static kb_pool_shot shot_for(const kb_pool_state *s, const kb_physics_world *w, uint8_t first, uint16_t pocketed)
{
    kb_pool_shot shot;
    kb_pool_shot_begin(&shot, s, w, KB_POOL_NO_POCKET);
    shot.first_hit = first;
    shot.rail_after_contact = true;
    shot.pocketed = pocketed;
    for (uint8_t i = 1; i < 16; ++i)
        if (pocketed & B(i)) {
            shot.pocket_of[i] = 0;
            if (shot.first_pocketed == KB_POOL_NO_BALL) shot.first_pocketed = i;
        }
    return shot;
}

static void remove_balls(kb_physics_world *w, uint16_t mask)
{
    for (uint8_t i = 1; i < 16; ++i)
        if (mask & B(i)) {
            w->balls[i].active = false;
            w->balls[i].pocketed = true;
        }
}

static void test_eight_ball_rules(void)
{
    kb_physics_world w;
    kb_pool_state s;
    kb_pool_result r;
    kb_pool_shot shot;

    /* Rack layout: 15 balls, 8 in the centre of the third row. */
    setup(&w, &s, KB_GAME_EIGHT_BALL);
    unsigned active = 0;
    for (int i = 1; i < 16; ++i) active += w.balls[i].active;
    CHECK(active == 15);
    CHECK(kb_pool_legal_targets(&s, &w) == 0xfffe);

    /* Legal break with a pot keeps the turn and leaves the table open. */
    shot = shot_for(&s, &w, 1, B(3) | B(12));
    remove_balls(&w, B(3) | B(12));
    CHECK(kb_pool_resolve(&s, &shot, &r));
    CHECK(r.legal && r.continue_turn && s.player == 0 && s.group[0] == KB_GROUP_OPEN);
    CHECK(s.phase == KB_POOL_AIM);

    /* Open table: potting a stripe assigns stripes. */
    shot = shot_for(&s, &w, 10, B(10));
    remove_balls(&w, B(10));
    CHECK(kb_pool_resolve(&s, &shot, &r));
    CHECK(r.event == KB_POOL_EVENT_GROUP_ASSIGNED && s.group[0] == KB_GROUP_STRIPES && s.group[1] == KB_GROUP_SOLIDS);
    CHECK(r.continue_turn);

    /* Hitting an opponent ball first is a foul: ball in hand anywhere. */
    shot = shot_for(&s, &w, 2, 0);
    CHECK(kb_pool_resolve(&s, &shot, &r));
    CHECK(r.foul == KB_POOL_FOUL_WRONG_BALL && s.player == 1 && s.phase == KB_POOL_BALL_IN_HAND && !s.kitchen);

    /* No rail after contact. */
    shot = shot_for(&s, &w, 1, 0);
    shot.rail_after_contact = false;
    CHECK(kb_pool_resolve(&s, &shot, &r));
    CHECK(r.foul == KB_POOL_FOUL_NO_RAIL && s.player == 0);

    /* Potting the 8 early loses. */
    shot = shot_for(&s, &w, 9, B(8));
    CHECK(kb_pool_resolve(&s, &shot, &r));
    CHECK(r.game_over && r.winner == 1 && r.event == KB_POOL_EVENT_LOSS_EARLY_EIGHT);

    /* On the 8: called pocket wins, wrong pocket or scratch loses. */
    for (int variant = 0; variant < 3; ++variant) {
        setup(&w, &s, KB_GAME_EIGHT_BALL);
        s.phase = KB_POOL_AIM;
        s.group[0] = KB_GROUP_SOLIDS;
        s.group[1] = KB_GROUP_STRIPES;
        remove_balls(&w, 0x00fe);
        CHECK(kb_pool_on_eight(&s, &w));
        CHECK(kb_pool_legal_targets(&s, &w) == B(8));
        kb_pool_shot_begin(&shot, &s, &w, 4);
        shot.first_hit = 8;
        shot.rail_after_contact = true;
        shot.pocketed = B(8);
        shot.pocket_of[8] = variant == 1 ? 2 : 4;
        shot.cue_pocketed = variant == 2;
        CHECK(kb_pool_resolve(&s, &shot, &r));
        CHECK(r.game_over);
        CHECK(r.winner == (variant == 0 ? 0 : 1));
    }

    /* 8 on the break is re-spotted; a break scratch gives ball in hand in
     * the kitchen. */
    setup(&w, &s, KB_GAME_EIGHT_BALL);
    shot = shot_for(&s, &w, 1, B(8));
    shot.cue_pocketed = true;
    remove_balls(&w, B(8));
    CHECK(kb_pool_resolve(&s, &shot, &r));
    CHECK(!r.game_over && r.respot_ball == 8 && r.event == KB_POOL_EVENT_EIGHT_RESPOTTED);
    CHECK(s.player == 1 && s.phase == KB_POOL_BALL_IN_HAND && s.kitchen);
    CHECK(!(s.pocketed & B(8)));
    CHECK(kb_pool_spot_ball(&w, 8) && w.balls[8].active);
    CHECK(!kb_pool_cue_placement_valid(&w, true, 0.0, 0.0));
    CHECK(kb_pool_cue_placement_valid(&w, true, 0.1, kb_pool_head_string_y(&w) - 0.1));

    /* Illegal break: nothing pocketed and fewer than four balls to a rail. */
    setup(&w, &s, KB_GAME_EIGHT_BALL);
    shot = shot_for(&s, &w, 1, 0);
    shot.rail_balls = B(2) | B(3);
    CHECK(kb_pool_resolve(&s, &shot, &r));
    CHECK(r.foul == KB_POOL_FOUL_ILLEGAL_BREAK && s.player == 1);
}

static void test_nine_ball_rules(void)
{
    kb_physics_world w;
    kb_pool_state s;
    kb_pool_result r;
    kb_pool_shot shot;
    setup(&w, &s, KB_GAME_NINE_BALL);
    unsigned active = 0;
    for (int i = 1; i < 16; ++i) active += w.balls[i].active;
    CHECK(active == 9);
    CHECK(kb_pool_legal_targets(&s, &w) == B(1));

    /* 9 on the break wins. */
    shot = shot_for(&s, &w, 1, B(9));
    CHECK(kb_pool_resolve(&s, &shot, &r));
    CHECK(r.game_over && r.winner == 0 && r.event == KB_POOL_EVENT_WIN_BREAK_NINE);

    /* Wrong ball first: the 9 comes back and the opponent has ball in hand. */
    setup(&w, &s, KB_GAME_NINE_BALL);
    s.phase = KB_POOL_AIM;
    shot = shot_for(&s, &w, 5, B(9));
    CHECK(kb_pool_resolve(&s, &shot, &r));
    CHECK(!r.game_over && r.respot_ball == 9 && s.player == 1 && s.phase == KB_POOL_BALL_IN_HAND);

    /* Three consecutive fouls lose. */
    setup(&w, &s, KB_GAME_NINE_BALL);
    s.phase = KB_POOL_AIM;
    for (int i = 0; i < 3; ++i) {
        s.player = 0;
        shot = shot_for(&s, &w, 0, 0);
        CHECK(kb_pool_resolve(&s, &shot, &r));
        if (i < 2) CHECK(!r.game_over && s.fouls[0] == (uint8_t)(i + 1));
    }
    CHECK(r.game_over && r.winner == 1 && r.event == KB_POOL_EVENT_LOSS_THREE_FOULS);

    /* A combination: hit the 1 first, pocket the 9. */
    setup(&w, &s, KB_GAME_NINE_BALL);
    s.phase = KB_POOL_AIM;
    shot = shot_for(&s, &w, 1, B(9));
    CHECK(kb_pool_resolve(&s, &shot, &r));
    CHECK(r.game_over && r.winner == 0 && r.event == KB_POOL_EVENT_WIN_NINE);
}

static void test_practice_rules(void)
{
    kb_physics_world w;
    kb_pool_state s;
    kb_pool_result r;
    setup(&w, &s, KB_GAME_PRACTICE);
    kb_pool_shot shot = shot_for(&s, &w, 0, 0);
    shot.cue_pocketed = true;
    CHECK(kb_pool_resolve(&s, &shot, &r));
    CHECK(s.player == 0 && s.phase == KB_POOL_BALL_IN_HAND && !s.kitchen);
    shot = shot_for(&s, &w, 3, 0xfffe);
    CHECK(kb_pool_resolve(&s, &shot, &r));
    CHECK(r.game_over && r.event == KB_POOL_EVENT_RACK_CLEARED);
}

static void test_prediction(void)
{
    kb_physics_world w;
    kb_physics_profile p = kb_physics_default_profile();
    kb_physics_world_init(&w, &p);
    kb_physics_ball_set(&w, 0, (kb_vec3){0, -0.5, 0});
    kb_physics_ball_set(&w, 1, (kb_vec3){0, 0, 0});
    kb_aim_prediction pr;
    CHECK(kb_aim_predict(&w, 1.5707963267948966, 0, &pr));
    CHECK(pr.hits_ball && pr.ball == 1);
    CHECK(fabs(pr.contact[1] - (-2 * p.ball_radius)) < 1e-6);
    CHECK(fabs(pr.object_dir[1] - 1.0) < 1e-6);
    /* Straight at the far rail: the object path ends at the rail. */
    CHECK(fabs(pr.object_end[1] - (p.table_half_length - p.ball_radius)) < 1e-6);
    /* Miss everything: bounce off the side rail. */
    CHECK(kb_aim_predict(&w, 0.0, 0, &pr));
    CHECK(pr.hits_cushion && !pr.hits_ball && pr.bounce_dir[0] < 0);
    /* Straight toward a corner pocket. */
    kb_physics_ball_set(&w, 2, (kb_vec3){0.4, 0.9, 0});
    double from[2] = {0.4, 0.9}, dir[2] = {0.235, 0.37};
    double l = sqrt(dir[0] * dir[0] + dir[1] * dir[1]);
    dir[0] /= l;
    dir[1] /= l;
    double rail = kb_aim_rail_distance(&p, from, dir, NULL);
    CHECK(kb_aim_pocket_along(&p, from, dir, rail) == 5);
}

typedef struct game_stats {
    unsigned games, shots, pots, fouls, decided;
} game_stats;

static void play(kb_game_type type, kb_ai_level a, kb_ai_level b, uint64_t seed, game_stats *st)
{
    kb_physics_world w;
    kb_pool_state s;
    setup(&w, &s, type);
    kb_pool_rack(&w, type, seed);
    ++st->games;
    for (int turn = 0; turn < 160; ++turn) {
        kb_ai_level level = s.player == 0 ? a : b;
        kb_ai_shot shot = kb_ai_plan(&s, &w, level, seed * 977u + (uint64_t)turn);
        if (s.phase == KB_POOL_BALL_IN_HAND || s.phase == KB_POOL_BREAK) {
            CHECK(shot.place_cue);
            CHECK(kb_pool_cue_placement_valid(&w, s.phase == KB_POOL_BREAK || s.kitchen, shot.cue_x, shot.cue_y));
        }
        kb_pool_result r;
        kb_pool_shot rec;
        uint8_t called = shot.pocket >= 0 ? (uint8_t)shot.pocket : KB_POOL_NO_POCKET;
        if (!kb_ai_simulate(&w, &s, &shot, called, &r, &rec)) {
            CHECK(!"simulation failed");
            return;
        }
        ++st->shots;
        if (r.foul) ++st->fouls;
        for (int i = 1; i < 16; ++i)
            if (r.scored & B(i)) ++st->pots;
        if (r.respot_ball != KB_POOL_NO_BALL) CHECK(kb_pool_spot_ball(&w, r.respot_ball));
        if (r.game_over) {
            ++st->decided;
            return;
        }
        if (s.phase == KB_POOL_BALL_IN_HAND) {
            double x, y;
            double hy = s.kitchen ? kb_pool_head_string_y(&w) - 0.2 : 0.0;
            CHECK(kb_pool_find_placement(&w, s.kitchen, 0.0, hy, &x, &y));
            kb_physics_ball_set(&w, 0, (kb_vec3){x, y, 0});
        }
        CHECK(kb_physics_world_valid(&w));
    }
}

int main(void)
{
    test_eight_ball_rules();
    test_nine_ball_rules();
    test_practice_rules();
    test_prediction();

    clock_t start = clock();
    game_stats master = {0}, rookie = {0}, nine = {0};
    for (uint64_t g = 0; g < 2; ++g) play(KB_GAME_EIGHT_BALL, KB_AI_MASTER, KB_AI_MASTER, 100 + g, &master);
    for (uint64_t g = 0; g < 2; ++g) play(KB_GAME_EIGHT_BALL, KB_AI_ROOKIE, KB_AI_ROOKIE, 200 + g, &rookie);
    for (uint64_t g = 0; g < 2; ++g) play(KB_GAME_NINE_BALL, KB_AI_PRO, KB_AI_AMATEUR, 300 + g, &nine);
    double secs = (double)(clock() - start) / CLOCKS_PER_SEC;
    printf("ai master: games=%u decided=%u shots=%u pots=%u fouls=%u\n", master.games, master.decided, master.shots,
           master.pots, master.fouls);
    printf("ai rookie: games=%u decided=%u shots=%u pots=%u fouls=%u\n", rookie.games, rookie.decided, rookie.shots,
           rookie.pots, rookie.fouls);
    printf("ai 9-ball: games=%u decided=%u shots=%u pots=%u fouls=%u  (%.1fs)\n", nine.games, nine.decided,
           nine.shots, nine.pots, nine.fouls, secs);
    CHECK(master.decided == master.games);
    CHECK(nine.decided == nine.games);
    /* Masters pot far more per shot than rookies. */
    CHECK((double)master.pots / master.shots > (double)rookie.pots / rookie.shots);
    if (failures) {
        fprintf(stderr, "%d pool test failures\n", failures);
        return 1;
    }
    puts("pool rules and AI tests passed");
    return 0;
}
