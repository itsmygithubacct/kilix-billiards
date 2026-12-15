/* Headless tests for the unified game session, the v4 stores and the
 * trick-shot challenges. */
#include "kb_challenge.h"
#include "kb_content.h"
#include "kb_game.h"
#include "kb_persist.h"
#include "kb_session.h"
#include "kb_session_internal.h"
#include "kb_store.h"

#include <assert.h>
#include <math.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define W 960u
#define H 540u

static void remove_tree(const char *root)
{
    char app[640];
    (void)snprintf(app, sizeof app, "%s/kilix-billiards", root);
    DIR *d = opendir(app);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d)) != NULL) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            char path[1024];
            (void)snprintf(path, sizeof path, "%s/%s", app, e->d_name);
            (void)unlink(path);
        }
        closedir(d);
        (void)rmdir(app);
    }
    (void)rmdir(root);
}

static void make_root(char *root, size_t cap)
{
    const char *tmp = getenv("TMPDIR");
    (void)snprintf(root, cap, "%s/kb-session-XXXXXX", tmp && tmp[0] ? tmp : "/tmp");
    assert(mkdtemp(root) != NULL);
}

static void key(kb_session *s, uint32_t k)
{
    kb_input in;
    memset(&in, 0, sizeof in);
    in.kind = KB_INPUT_KEY;
    in.key = k;
    in.pressed = true;
    kb_session_input(s, &in);
}

static void key_event(kb_session *s, uint32_t k, bool pressed, bool repeat)
{
    kb_input in;
    memset(&in, 0, sizeof in);
    in.kind = KB_INPUT_KEY;
    in.key = k;
    in.pressed = pressed;
    in.repeat = repeat;
    kb_session_input(s, &in);
}

static void run(kb_session *s, double seconds)
{
    for (double t = 0; t < seconds; t += 1.0 / 60.0) assert(kb_session_update(s, 1.0 / 60.0));
}

static unsigned overlay_pixels(kb_session *s, kb_canvas *c)
{
    kb_scene_view v;
    kb_session_frame(s, W, H, &v, c);
    unsigned n = 0;
    for (size_t i = 0; i < (size_t)W * H; ++i) n += (c->px[i] >> 24) != 0;
    return n;
}

/* Waits until the session is idle on a human turn (or the game ended). */
static void settle(kb_session *s, double limit)
{
    for (double t = 0; t < limit; t += 1.0 / 30.0) {
        if (!kb_session_busy(s) && kb_session_screen(s) != KB_SCREEN_ATTRACT) return;
        assert(kb_session_update(s, 1.0 / 30.0));
    }
}

static kb_session *make(const char *dir, kb_launch launch)
{
    kb_session_options o;
    kb_session_options_default(&o);
    o.audio = false;
    o.persist = dir != NULL;
    o.storage_dir = dir;
    o.launch = launch;
    o.seed = 42;
    kb_session *s = kb_session_create(&o);
    assert(s);
    return s;
}

static void test_store_roundtrip(void)
{
    kb_prefs p, q;
    uint8_t buf[KB_GAME_SAVE_MAX_SIZE];
    size_t n = 0;
    kb_prefs_default(&p);
    assert(kb_prefs_valid(&p));
    p.cloth = KB_CLOTH_BLUE;
    p.difficulty = KB_AI_MASTER;
    p.aim_assist = KB_ASSIST_PREF_BASIC;
    p.music_volume = 30;
    assert(kb_prefs_encode(&p, buf, sizeof buf, &n) && n == KB_PREFS_ENCODED_SIZE);
    assert(kb_prefs_decode(buf, n, &q));
    assert(q.cloth == KB_CLOTH_BLUE && q.difficulty == KB_AI_MASTER && q.aim_assist == KB_ASSIST_PREF_BASIC &&
           q.music_volume == 30);
    buf[0] ^= 0xff;
    assert(!kb_prefs_decode(buf, n, &q));

    /* Version-3 settings migrate into preferences. */
    kb_settings old;
    kb_settings_default(&old);
    old.master_volume = 55;
    old.show_aim_guide = false;
    old.high_contrast = true;
    assert(kb_settings_encode(&old, buf, sizeof buf, &n));
    assert(kb_prefs_from_legacy(buf, n, &q));
    assert(q.master_volume == 55 && q.high_contrast && q.aim_assist == KB_ASSIST_PREF_OFF);

    /* A 0.2 match save (physics v1) becomes a resumable game under the
     * current physics: positions and the rules state carry over. */
    {
        static uint8_t match_buf[KB_MATCH_SAVE_MAX_SIZE];
        size_t mn = 0;
        kb_physics_world mw;
        kb_match mm;
        kb_game_save g;
        kb_runtime_content legacy = kb_runtime_content_canonical(1u), current = kb_runtime_content_canonical(2u);
        assert(kb_game_begin_profile(&mw, &mm, 4242, &legacy.physics));
        assert(kb_match_save_encode(&mm, &mw, match_buf, sizeof match_buf, &mn));
        assert(kb_game_save_from_legacy(match_buf, mn, &current, &g));
        assert(g.state.type == KB_GAME_EIGHT_BALL && g.opponent == KB_OPPONENT_HUMAN && g.seed == mm.rack_seed);
        for (unsigned i = 0; i < KB_MAX_BALLS; ++i)
            if (g.balls[i].active) assert(g.balls[i].x == mw.balls[i].position.x && g.balls[i].y == mw.balls[i].position.y);
        /* A save that claims the current physics is not a 0.2 save. */
        assert(kb_game_begin_profile(&mw, &mm, 4242, &current.physics));
        assert(kb_match_save_encode_content(&mm, &mw, &current, match_buf, sizeof match_buf, &mn));
        assert(!kb_game_save_from_legacy(match_buf, mn, &current, &g));
    }

    kb_stats st, st2;
    kb_stats_default(&st);
    st.won[1][2] = 7;
    st.played[1][2] = 9;
    st.stars[3] = 2;
    st.best_run = 6;
    assert(kb_stats_encode(&st, buf, sizeof buf, &n) && n == KB_STATS_ENCODED_SIZE);
    assert(kb_stats_decode(buf, n, &st2));
    assert(st2.won[1][2] == 7 && st2.played[1][2] == 9 && st2.stars[3] == 2 && st2.best_run == 6);

    kb_game_save g, g2;
    kb_physics_profile prof = kb_physics_default_profile();
    kb_physics_world w, w2;
    memset(&g, 0, sizeof g);
    kb_physics_world_init(&w, &prof);
    kb_pool_rack(&w, KB_GAME_NINE_BALL, 3);
    kb_pool_init(&g.state, KB_GAME_NINE_BALL);
    g.state.phase = KB_POOL_AIM;
    g.state.player = 1;
    g.opponent = KB_OPPONENT_CPU;
    g.level = KB_AI_PRO;
    g.aim = 1.25;
    g.shots[1] = 4;
    kb_game_save_capture(&g, &w);
    assert(kb_game_save_valid(&g));
    assert(kb_game_save_encode(&g, buf, sizeof buf, &n));
    assert(kb_game_save_decode(buf, n, &g2));
    assert(g2.state.type == KB_GAME_NINE_BALL && g2.state.player == 1 && g2.level == KB_AI_PRO &&
           g2.shots[1] == 4 && g2.aim == 1.25);
    kb_physics_world_init(&w2, &prof);
    kb_game_save_restore(&g2, &w2);
    for (unsigned i = 0; i < 10; ++i) {
        assert(w2.balls[i].active == w.balls[i].active);
        assert(w2.balls[i].position.x == w.balls[i].position.x);
    }
    assert(!w2.balls[12].active);
    for (size_t cut = 0; cut < n; cut += 7) assert(!kb_game_save_decode(buf, cut, &g2));
    printf("store roundtrip ok\n");
}

static void test_challenges(void)
{
    kb_physics_profile prof = kb_physics_default_profile();
    assert(kb_challenge_count() >= 10 && kb_challenge_count() <= KB_CHALLENGE_SLOTS);
    for (unsigned i = 0; i < kb_challenge_count(); ++i) {
        const kb_challenge *c = kb_challenge_get(i);
        kb_physics_world w;
        assert(c && c->name && c->goal && c->hint && c->targets);
        assert(c->par >= 1 && c->limit >= c->par);
        assert(kb_challenge_setup(c, &w, &prof));
        assert(w.balls[0].active);
        for (unsigned b = 1; b < KB_MAX_BALLS; ++b)
            if (c->targets & (1u << b)) assert(w.balls[b].active);
        assert(kb_challenge_stars(c, c->par) == 3);
        assert(kb_challenge_stars(c, c->par + 1u) == 2);
        assert(kb_challenge_stars(c, c->par + 5u) == 1);
    }
    assert(kb_challenge_get(kb_challenge_count()) == NULL);
    printf("challenges ok (%u)\n", kb_challenge_count());
}

static void test_menus(void)
{
    kb_canvas c;
    assert(kb_canvas_init(&c, (int)W, (int)H));
    kb_session *s = make(NULL, KB_LAUNCH_TITLE);
    assert(kb_session_screen(s) == KB_SCREEN_TITLE);
    assert(overlay_pixels(s, &c) > 1000);
    key(s, KB_KEY_ESCAPE);
    assert(kb_session_screen(s) == KB_SCREEN_TITLE && !kb_session_quit_requested(s));

    /* Every top-level screen draws something and Escape returns. */
    const struct {
        int down;
        kb_session_screen_id want;
    } go[] = {{3, KB_SCREEN_CHALLENGES}, {4, KB_SCREEN_STATS}, {5, KB_SCREEN_SETTINGS}, {6, KB_SCREEN_HELP}};
    for (size_t i = 0; i < sizeof go / sizeof go[0]; ++i) {
        for (int k = 0; k < go[i].down; ++k) key(s, KB_KEY_DOWN);
        key(s, KB_KEY_ENTER);
        assert(kb_session_screen(s) == go[i].want);
        assert(overlay_pixels(s, &c) > 1000);
        key(s, KB_KEY_ESCAPE);
        assert(kb_session_screen(s) == KB_SCREEN_TITLE);
        for (int k = 0; k < go[i].down; ++k) key(s, KB_KEY_UP);
    }
    /* Help pages cycle. */
    for (int k = 0; k < 6; ++k) key(s, KB_KEY_DOWN);
    key(s, KB_KEY_ENTER);
    for (int k = 0; k < 7; ++k) {
        key(s, KB_KEY_RIGHT);
        assert(overlay_pixels(s, &c) > 1000);
    }
    key(s, KB_KEY_ESCAPE);
    for (int k = 0; k < 6; ++k) key(s, KB_KEY_UP);

    /* Settings adjust without persistence. */
    for (int k = 0; k < 5; ++k) key(s, KB_KEY_DOWN);
    key(s, KB_KEY_ENTER);
    uint32_t before = kb_session_cloth_rgb(s);
    for (int k = 0; k < 5; ++k) key(s, KB_KEY_DOWN); /* cloth row */
    key(s, KB_KEY_RIGHT);
    assert(kb_session_cloth_rgb(s) != before);
    key(s, KB_KEY_ESCAPE);
    for (int k = 0; k < 5; ++k) key(s, KB_KEY_UP);

    /* Idle title starts the attract demo; any key leaves it. */
    run(s, 31.0);
    assert(kb_session_screen(s) == KB_SCREEN_ATTRACT);
    run(s, 4.0);
    assert(overlay_pixels(s, &c) > 100);
    key(s, 'x');
    assert(kb_session_screen(s) == KB_SCREEN_TITLE);

    /* Mouse: clicking the second menu item opens 8-ball setup. */
    (void)overlay_pixels(s, &c);
    bool clicked = false;
    for (int y = 0; y < (int)H && !clicked; y += 4) {
        kb_input in;
        memset(&in, 0, sizeof in);
        in.kind = KB_INPUT_POINTER_MOVE;
        in.x = 160;
        in.y = y;
        kb_session_input(s, &in);
        in.kind = KB_INPUT_POINTER_BUTTON;
        in.button = 1;
        in.pressed = true;
        kb_session_input(s, &in);
        in.pressed = false;
        kb_session_input(s, &in);
        if (kb_session_screen(s) == KB_SCREEN_SETUP) clicked = true;
    }
    assert(clicked);
    key(s, KB_KEY_ESCAPE);
    assert(kb_session_screen(s) == KB_SCREEN_TITLE);
    kb_session_destroy(s);
    kb_canvas_free(&c);
    printf("menus ok\n");
}

static void test_match_vs_cpu(void)
{
    kb_canvas c;
    assert(kb_canvas_init(&c, (int)W, (int)H));
    kb_session *s = make(NULL, KB_LAUNCH_TITLE);
    key(s, KB_KEY_ENTER); /* Play 8-Ball */
    assert(kb_session_screen(s) == KB_SCREEN_SETUP);
    key(s, KB_KEY_ENTER); /* Start */
    assert(kb_session_screen(s) == KB_SCREEN_GAME);
    const kb_pool_state *ps = kb_session_pool(s);
    assert(ps->type == KB_GAME_EIGHT_BALL && ps->phase == KB_POOL_BREAK);
    assert(overlay_pixels(s, &c) > 1000);

    /* A held Escape must not resume play as soon as the menu appears. */
    key(s, KB_KEY_ESCAPE);
    assert(kb_session_screen(s) == KB_SCREEN_PAUSE);
    {
        kb_input held = {.kind = KB_INPUT_KEY, .key = KB_KEY_ESCAPE,
                         .pressed = true, .repeat = true};
        kb_session_input(s, &held);
        assert(kb_session_screen(s) == KB_SCREEN_PAUSE && !kb_session_quit_requested(s));
    }
    key(s, KB_KEY_ESCAPE);
    assert(kb_session_screen(s) == KB_SCREEN_GAME);
    key(s, KB_KEY_ESCAPE);
    key(s, KB_KEY_ENTER);
    assert(kb_session_screen(s) == KB_SCREEN_GAME);

    unsigned human_shots = 0;
    bool saw_cpu = false;
    for (int turn = 0; turn < 60 && kb_session_screen(s) == KB_SCREEN_GAME; ++turn) {
        settle(s, 60.0);
        if (kb_session_screen(s) != KB_SCREEN_GAME) break;
        uint32_t before = ps->shot_number;
        /* Ball in hand: confirm the default spot; then shoot at full power. */
        key(s, KB_KEY_ENTER);
        run(s, 0.1);
        for (int k = 0; k < 8; ++k) key(s, KB_KEY_UP);
        key(s, KB_KEY_SPACE);
        settle(s, 60.0);
        if (kb_session_screen(s) != KB_SCREEN_GAME) break;
        assert(ps->shot_number > before);
        if (ps->shot_number > before + 1u) saw_cpu = true;
        ++human_shots;
        (void)overlay_pixels(s, &c);
    }
    assert(human_shots >= 2);
    assert(saw_cpu);
    printf("match vs cpu ok (%u human shots, shot %u, screen %d)\n", human_shots, ps->shot_number,
           (int)kb_session_screen(s));
    kb_session_destroy(s);
    kb_canvas_free(&c);
}

static void test_resume(void)
{
    char root[512];
    make_root(root, sizeof root);
    kb_session_options o;
    kb_session_options_default(&o);
    o.audio = false;
    o.storage_dir = root;
    o.launch = KB_LAUNCH_NEW_GAME;
    o.game = KB_GAME_NINE_BALL;
    o.opponent = 1; /* hot seat */
    kb_session *s = kb_session_create(&o);
    assert(s && kb_session_screen(s) == KB_SCREEN_GAME);
    assert(kb_session_pool(s)->type == KB_GAME_NINE_BALL);
    key(s, KB_KEY_SPACE);
    settle(s, 60.0);
    uint32_t shot = kb_session_pool(s)->shot_number;
    uint8_t player = kb_session_pool(s)->player;
    double x = kb_session_world(s)->balls[1].position.x;
    assert(shot == 1);
    kb_session_destroy(s);

    s = make(root, KB_LAUNCH_MATCH);
    assert(kb_session_screen(s) == KB_SCREEN_GAME);
    assert(kb_session_pool(s)->type == KB_GAME_NINE_BALL);
    assert(kb_session_pool(s)->shot_number == shot && kb_session_pool(s)->player == player);
    assert(kb_session_world(s)->balls[1].position.x == x);
    kb_session_destroy(s);

    /* The title offers Continue for the saved game. */
    s = make(root, KB_LAUNCH_TITLE);
    key(s, KB_KEY_ENTER);
    assert(kb_session_screen(s) == KB_SCREEN_GAME && kb_session_pool(s)->shot_number == shot);
    kb_session_destroy(s);
    remove_tree(root);
    printf("resume ok\n");
}

static void test_practice_and_challenge(void)
{
    kb_session *s = make(NULL, KB_LAUNCH_PRACTICE);
    assert(kb_session_screen(s) == KB_SCREEN_GAME && kb_session_pool(s)->type == KB_GAME_PRACTICE);
    key(s, KB_KEY_SPACE);
    settle(s, 60.0);
    assert(kb_session_pool(s)->shot_number == 1);
    key(s, KB_KEY_BACKSPACE); /* undo */
    settle(s, 5.0);
    assert(kb_session_pool(s)->shot_number == 0);
    key(s, 'n');
    settle(s, 5.0);
    assert(kb_session_screen(s) == KB_SCREEN_GAME);
    kb_session_destroy(s);

    s = make(NULL, KB_LAUNCH_TITLE);
    for (int k = 0; k < 3; ++k) key(s, KB_KEY_DOWN);
    key(s, KB_KEY_ENTER);
    assert(kb_session_screen(s) == KB_SCREEN_CHALLENGES);
    key(s, KB_KEY_ENTER); /* Straight In */
    assert(kb_session_screen(s) == KB_SCREEN_GAME);
    /* The default aim points at the 1, straight into the corner. */
    for (int k = 0; k < 6; ++k) key(s, KB_KEY_UP);
    key(s, KB_KEY_SPACE);
    settle(s, 60.0);
    run(s, 3.0);
    kb_session_screen_id sc = kb_session_screen(s);
    assert(sc == KB_SCREEN_GAME || sc == KB_SCREEN_GAME_OVER);
    printf("practice and challenge ok (challenge screen %d)\n", (int)sc);
    kb_session_destroy(s);
}

/* Held keys move aim and power smoothly where releases are reported; a tap is
 * still one fine step; Space fast-forwards, then skips; the CPU can be hurried. */
static void test_responsiveness(void)
{
    kb_session *s = make(NULL, KB_LAUNCH_PRACTICE);
    kb_play *p = &s->play;
    settle(s, 2.0);
    assert(p->phase == KB_TURN_AIM);

    /* Without release events a press is one step and nothing more. */
    double a0 = p->aim;
    key(s, KB_KEY_LEFT);
    double tap = p->aim - a0;
    assert(tap > 0.004 && tap < 0.005);
    run(s, 1.0);
    assert(p->aim - a0 == tap);

    /* A terminal that reports releases: hold to sweep, release to stop. */
    key_event(s, KB_KEY_ENTER, false, false);
    assert(s->releases_seen);
    a0 = p->aim;
    key_event(s, KB_KEY_LEFT, true, false);
    run(s, 0.1);
    assert(fabs(p->aim - a0 - 0.0045) < 1e-9); /* still just the tap */
    for (int i = 0; i < 30; ++i) {
        key_event(s, KB_KEY_LEFT, true, true); /* auto-repeat keeps the hold alive */
        run(s, 1.0 / 30.0);
    }
    double swept = p->aim - a0;
    assert(swept > 0.12 && swept < 1.2);
    key_event(s, KB_KEY_LEFT, false, false);
    double stopped = p->aim;
    run(s, 0.5);
    assert(p->aim == stopped);

    /* A hold whose release is lost ends by itself. */
    key_event(s, KB_KEY_RIGHT, true, false);
    run(s, 2.0);
    double after = p->aim;
    run(s, 0.5);
    assert(p->aim == after && after < stopped);

    /* Power: hold up, then down. */
    p->power = 0.5;
    double pw = p->power;
    key_event(s, KB_KEY_UP, true, false);
    run(s, 0.6);
    key_event(s, KB_KEY_UP, false, false);
    assert(p->power > pw + 0.1);
    pw = p->power;
    key_event(s, KB_KEY_DOWN, true, false);
    run(s, 0.6);
    key_event(s, KB_KEY_DOWN, false, false);
    assert(p->power < pw - 0.1);

    /* Shoot, fast-forward, skip: the shot resolves within a couple of updates. */
    p->power = 1.0;
    key(s, KB_KEY_SPACE);
    run(s, 0.4);
    assert(p->phase == KB_TURN_MOVING);
    key(s, KB_KEY_SPACE);
    assert(p->fast && !p->skip);
    key(s, KB_KEY_SPACE);
    assert(p->skip);
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    assert(kb_session_update(s, 1.0 / 60.0));
    clock_gettime(CLOCK_MONOTONIC, &t1);
    printf("skip resolved the break in %.1f ms\n", (double)(t1.tv_sec - t0.tv_sec) * 1e3 + (double)(t1.tv_nsec - t0.tv_nsec) / 1e6);
    assert(p->phase != KB_TURN_MOVING);
    assert(kb_session_pool(s)->shot_number == 1);
    kb_session_destroy(s);

    /* The CPU's turn: Space hurries it along. */
    kb_session_options o;
    kb_session_options_default(&o);
    o.audio = false;
    o.persist = false;
    o.launch = KB_LAUNCH_NEW_GAME;
    o.opponent = 0;
    o.difficulty = KB_AI_ROOKIE;
    o.seed = 7;
    s = kb_session_create(&o);
    p = &s->play;
    double hurried = -1;
    for (int turn = 0; turn < 20 && hurried < 0; ++turn) {
        settle(s, 60.0);
        if (kb_session_screen(s) != KB_SCREEN_GAME) break;
        if (p->phase == KB_TURN_PLACE) {
            key(s, KB_KEY_ENTER);
            run(s, 0.1);
        }
        key(s, KB_KEY_SPACE);
        /* wait for the CPU to take over, then hurry it */
        for (double t = 0; t < 30 && p->phase != KB_TURN_THINK; t += 1.0 / 60.0) {
            assert(kb_session_update(s, 1.0 / 60.0));
            if (kb_session_screen(s) != KB_SCREEN_GAME || (p->phase == KB_TURN_AIM && !p->cpu[p->state.player])) break;
        }
        if (p->phase != KB_TURN_THINK) continue;
        uint32_t shot = kb_session_pool(s)->shot_number;
        key(s, KB_KEY_SPACE);
        assert(p->hurry);
        double t = 0;
        while (kb_session_pool(s)->shot_number == shot && p->phase != KB_TURN_MOVING && t < 10) {
            assert(kb_session_update(s, 1.0 / 60.0));
            t += 1.0 / 60.0;
        }
        hurried = t;
    }
    printf("responsiveness ok (hurried CPU shot after %.2f s)\n", hurried);
    assert(hurried >= 0 && hurried < 1.0);
    kb_session_destroy(s);
}

static void test_actions(void)
{
    kb_input in;
    assert(kb_session_action_input(KB_ACTION_CONFIRM, true, false, &in) && in.key == KB_KEY_ENTER);
    assert(kb_session_action_input(KB_ACTION_AIM_LEFT, true, true, &in) && in.key == KB_KEY_LEFT && in.repeat);
    assert(kb_session_action_input(KB_ACTION_PAUSE, true, false, &in) && in.key == 'p');
    assert(!kb_session_action_input(KB_ACTION_COUNT, true, false, &in));
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    test_store_roundtrip();
    test_challenges();
    test_actions();
    test_menus();
    test_match_vs_cpu();
    test_resume();
    test_practice_and_challenge();
    test_responsiveness();
    printf("test_session: ok\n");
    return 0;
}
