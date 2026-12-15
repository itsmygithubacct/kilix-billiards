#include "kb_session_internal.h"

#include "kb_ball_texture.h"
#include "kb_paths.h"
#include "kb_table.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265358979323846
#define STEP (1.0 / (double)KB_PHYSICS_HZ)
#define ATTRACT_IDLE 30.0
#define STROKE_SECONDS 0.35   /* cue wind-up before the strike */
#define SETTLE_SECONDS 0.35   /* pause after the balls stop */
/* Held keys: a tap moves one step; holding past HOLD_DELAY moves smoothly,
 * accelerating over HOLD_RAMP seconds.  HOLD_LOST ends a hold whose release
 * never arrived (focus change, a dropped event). */
#define HOLD_DELAY 0.14
#define HOLD_RAMP 1.1
#define HOLD_LOST 1.2

static const uint32_t cloth_colors[KB_CLOTH_COUNT][3] = {
    {26, 112, 68}, {28, 84, 140}, {120, 30, 42}, {60, 72, 84}};
static const char *cloth_names[KB_CLOTH_COUNT] = {"Green", "Blue", "Burgundy", "Slate"};

/* --- small helpers ---------------------------------------------------- */

static double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

static double wrap_angle(double a)
{
    while (a > PI) a -= 2 * PI;
    while (a < -PI) a += 2 * PI;
    return a;
}

static uint64_t rng_next(uint64_t *s)
{
    uint64_t z = (*s += UINT64_C(0x9e3779b97f4a7c15));
    z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
    return z ^ (z >> 31);
}

static double rng_unit(uint64_t *s) { return (double)(rng_next(s) >> 11) * (1.0 / 9007199254740992.0); }

kb_session_screen_id kb_ses_top(const kb_session *s) { return s->depth > 0 ? s->stack[s->depth - 1] : KB_SCREEN_TITLE; }

static void push(kb_session *s, kb_session_screen_id id)
{
    if (s->depth < KB_STACK_DEPTH) s->stack[s->depth++] = id;
    s->sel[id] = id == KB_SCREEN_SETTINGS || id == KB_SCREEN_HELP ? s->sel[id] : 0;
    s->hover = -1;
}

static void pop(kb_session *s)
{
    if (s->depth > 1) --s->depth;
    s->hover = -1;
}

static void reset_to(kb_session *s, kb_session_screen_id id)
{
    s->depth = 0;
    push(s, id);
}

static void cue(kb_session *s, kb_audio_cue c, uint16_t gain)
{
    (void)kb_audio_frame_add_cue(&s->aframe, c, gain, 0);
}

static void banner(kb_session *s, const char *title, const char *sub, uint32_t rgb, double seconds)
{
    (void)snprintf(s->banner, sizeof s->banner, "%s", title ? title : "");
    (void)snprintf(s->banner_sub, sizeof s->banner_sub, "%s", sub ? sub : "");
    s->banner_rgb = rgb;
    s->banner_t = 0;
    s->banner_len = seconds;
}

static void apply_audio(kb_session *s)
{
    if (!s->audio_ready) return;
    const kb_prefs *p = &s->prefs;
    float fx = (float)p->effects_volume / 100.0f;
    /* 0.8: about 2 dB of headroom so a break's pile-up of clicks stays clean */
    kilix_game_audio_set_bus(&s->audio, KILIX_GAME_AUDIO_BUS_MASTER, p->muted ? 0.0f : 0.8f * (float)p->master_volume / 100.0f);
    kilix_game_audio_set_bus(&s->audio, KILIX_GAME_AUDIO_BUS_SFX, fx);
    kilix_game_audio_set_bus(&s->audio, KILIX_GAME_AUDIO_BUS_UI, fx);
    kilix_game_audio_set_bus(&s->audio, KILIX_GAME_AUDIO_BUS_AMBIENCE, fx * 0.45f);
    kilix_game_audio_set_bus(&s->audio, KILIX_GAME_AUDIO_BUS_MUSIC, (float)p->music_volume / 100.0f * 0.5f);
}

static void set_music(kb_session *s, int scene)
{
    if (s->music == scene) return;
    s->music = scene;
    (void)kb_audio_runtime_set_music(&s->audio, s->audio_ready, (kb_audio_music_scene)scene);
}

static void save_prefs(kb_session *s)
{
    if (!s->opt.persist || s->prefs_blocked) return;
    if (!kb_storage_save_prefs(&s->storage, &s->prefs)) {
        s->prefs_blocked = true;
        (void)kb_notice_post(&s->notice, KB_NOTICE_SAVE_FAILED, 6000, false);
    }
}

static void save_stats(kb_session *s)
{
    if (!s->opt.persist || s->stats_blocked) return;
    if (!kb_storage_save_stats(&s->storage, &s->stats)) {
        s->stats_blocked = true;
        (void)kb_notice_post(&s->notice, KB_NOTICE_SAVE_FAILED, 6000, false);
    }
}

static bool saveable(const kb_session *s)
{
    const kb_play *p = &s->play;
    return p->active && !p->attract && p->challenge < 0 && p->type != KB_GAME_PRACTICE &&
           p->state.phase != KB_POOL_GAME_OVER;
}

static void save_game(kb_session *s)
{
    kb_play *p = &s->play;
    if (!s->opt.persist || s->game_blocked || !saveable(s)) return;
    kb_game_save g;
    memset(&g, 0, sizeof g);
    g.state = p->state;
    g.opponent = p->cpu[1] ? KB_OPPONENT_CPU : KB_OPPONENT_HUMAN;
    g.level = (uint8_t)p->level;
    g.seed = p->seed;
    g.aim = wrap_angle(p->aim);
    for (int i = 0; i < 2; ++i) {
        g.runs[i] = p->run[i];
        g.shots[i] = p->shots[i];
        g.pots[i] = p->pots[i];
        g.fouls[i] = p->fouls[i];
    }
    kb_game_save_capture(&g, &p->world);
    if (p->state.phase == KB_POOL_BALL_IN_HAND) g.balls[0].active = false;
    if (!kb_storage_save_game(&s->storage, &g)) {
        s->game_blocked = true;
        (void)kb_notice_post(&s->notice, KB_NOTICE_SAVE_FAILED, 6000, false);
        return;
    }
    s->save = g;
    s->have_save = true;
}

static void clear_saved_game(kb_session *s)
{
    if (s->opt.persist && s->have_save) (void)kb_storage_clear_game(&s->storage);
    s->have_save = false;
}

const char *kb_ses_player_name(const kb_session *s, int player)
{
    static char buf[2][32];
    const kb_play *p = &s->play;
    if (p->type == KB_GAME_PRACTICE || p->challenge >= 0) return "You";
    if (p->attract) {
        (void)snprintf(buf[player & 1], sizeof buf[0], "CPU %d", player + 1);
        return buf[player & 1];
    }
    if (p->cpu[player]) {
        (void)snprintf(buf[player & 1], sizeof buf[0], "CPU %s", kb_ai_level_name(p->level));
        return buf[player & 1];
    }
    if (p->cpu[0] || p->cpu[1]) return "You";
    return player == 0 ? "Player 1" : "Player 2";
}

bool kb_ses_human_turn(const kb_session *s)
{
    const kb_play *p = &s->play;
    return p->active && !p->attract && !p->cpu[p->state.player];
}

int kb_ses_effective_assist(const kb_session *s)
{
    const kb_play *p = &s->play;
    switch (s->prefs.aim_assist) {
    case KB_ASSIST_PREF_OFF: return KB_AIM_ASSIST_OFF;
    case KB_ASSIST_PREF_BASIC: return KB_AIM_ASSIST_BASIC;
    case KB_ASSIST_PREF_FULL: return KB_AIM_ASSIST_FULL;
    default: break;
    }
    if (p->active && (p->cpu[0] || p->cpu[1]) && p->level >= KB_AI_PRO) return KB_AIM_ASSIST_BASIC;
    return KB_AIM_ASSIST_FULL;
}

/* --- menus and settings ---------------------------------------------- */

static const char *title_items_save[] = {"Continue", "Play 8-Ball", "Play 9-Ball", "Practice", "Trick Shots",
                                         "Statistics", "Settings", "How to Play", "Quit"};
static const char *title_items[] = {"Play 8-Ball", "Play 9-Ball", "Practice", "Trick Shots",
                                    "Statistics", "Settings", "How to Play", "Quit"};
static const char *pause_items[] = {"Resume", "Restart", "Settings", "How to Play", "Main Menu", "Quit Game"};
static const char *over_items[] = {"Rematch", "Watch Replay", "Main Menu"};
static const char *over_items_noreplay[] = {"Rematch", "Main Menu"};
static const char *challenge_over_items[] = {"Next Challenge", "Retry", "Trick Shots", "Main Menu"};
static const char *setup_items[] = {"Game", "Opponent", "Difficulty", "Start", "Back"};

void kb_ses_menu_items(const kb_session *s, kb_session_screen_id screen, const char **items, int *count, int max)
{
    const char **src = NULL;
    int n = 0;
    switch (screen) {
    case KB_SCREEN_TITLE:
        src = s->have_save ? title_items_save : title_items;
        n = s->have_save ? 9 : 8;
        break;
    case KB_SCREEN_PAUSE:
        src = pause_items;
        n = 6;
        break;
    case KB_SCREEN_GAME_OVER:
        if (s->play.challenge >= 0) {
            src = challenge_over_items;
            n = 4;
        } else if (s->play.have_replay) {
            src = over_items;
            n = 3;
        } else {
            src = over_items_noreplay;
            n = 2;
        }
        break;
    case KB_SCREEN_SETUP:
        src = setup_items;
        n = 5;
        break;
    default: break;
    }
    if (n > max) n = max;
    for (int i = 0; i < n; ++i) items[i] = src[i];
    *count = n;
}

enum {
    SET_MASTER = 0,
    SET_EFFECTS,
    SET_MUSIC,
    SET_MUTE,
    SET_ASSIST,
    SET_CLOTH,
    SET_CAMERA,
    SET_MOTION,
    SET_CONTRAST,
    SET_HINTS,
    SET_RENDERER,
    SET_BACK,
    SET_COUNT
};

int kb_ses_setting_count(void) { return SET_COUNT; }

const char *kb_ses_setting_label(const kb_session *s, int row, char *value, size_t cap)
{
    static const char *assist[] = {"Auto", "Off", "Basic", "Full"};
    static const char *renderer[] = {"Auto", "GPU window", "Terminal"};
    const kb_prefs *p = &s->prefs;
    value[0] = 0;
    switch (row) {
    case SET_MASTER: (void)snprintf(value, cap, "%u%%", p->master_volume); return "Master volume";
    case SET_EFFECTS: (void)snprintf(value, cap, "%u%%", p->effects_volume); return "Effects volume";
    case SET_MUSIC: (void)snprintf(value, cap, "%u%%", p->music_volume); return "Music volume";
    case SET_MUTE: (void)snprintf(value, cap, "%s", p->muted ? "On" : "Off"); return "Mute";
    case SET_ASSIST: (void)snprintf(value, cap, "%s", assist[p->aim_assist % 4]); return "Aim assist";
    case SET_CLOTH: (void)snprintf(value, cap, "%s", cloth_names[p->cloth % KB_CLOTH_COUNT]); return "Cloth";
    case SET_CAMERA: (void)snprintf(value, cap, "%s", p->overhead_camera ? "Overhead" : "Behind cue"); return "Camera";
    case SET_MOTION: (void)snprintf(value, cap, "%s", p->reduced_motion ? "On" : "Off"); return "Reduced motion";
    case SET_CONTRAST: (void)snprintf(value, cap, "%s", p->high_contrast ? "On" : "Off"); return "High contrast";
    case SET_HINTS: (void)snprintf(value, cap, "%s", p->show_hints ? "On" : "Off"); return "Control hints";
    case SET_RENDERER: (void)snprintf(value, cap, "%s", renderer[p->renderer % 3]); return "Renderer (next launch)";
    case SET_BACK: return "Back";
    default: return "";
    }
}

static void adjust_setting(kb_session *s, int row, int dir)
{
    kb_prefs *p = &s->prefs;
    int step = dir * 10;
    switch (row) {
    case SET_MASTER: p->master_volume = (uint8_t)clampd(p->master_volume + step, 0, 100); break;
    case SET_EFFECTS: p->effects_volume = (uint8_t)clampd(p->effects_volume + step, 0, 100); break;
    case SET_MUSIC: p->music_volume = (uint8_t)clampd(p->music_volume + step, 0, 100); break;
    case SET_MUTE: p->muted = !p->muted; break;
    case SET_ASSIST: p->aim_assist = (uint8_t)((p->aim_assist + (dir < 0 ? 3 : 1)) % 4); break;
    case SET_CLOTH: p->cloth = (uint8_t)((p->cloth + (dir < 0 ? KB_CLOTH_COUNT - 1 : 1)) % KB_CLOTH_COUNT); break;
    case SET_CAMERA:
        p->overhead_camera = !p->overhead_camera;
        s->cam.overhead = p->overhead_camera;
        break;
    case SET_MOTION: p->reduced_motion = !p->reduced_motion; break;
    case SET_CONTRAST: p->high_contrast = !p->high_contrast; break;
    case SET_HINTS: p->show_hints = !p->show_hints; break;
    case SET_RENDERER: p->renderer = (uint8_t)((p->renderer + (dir < 0 ? 2 : 1)) % 3); break;
    default: return;
    }
    apply_audio(s);
    save_prefs(s);
    cue(s, KB_AUDIO_CUE_UI_MOVE, 800);
}

uint32_t kb_session_cloth_rgb(const kb_session *s)
{
    const uint32_t *c = cloth_colors[s ? s->prefs.cloth % KB_CLOTH_COUNT : 0];
    return kb_rgb(c[0], c[1], c[2]);
}

/* --- game flow --------------------------------------------------------- */

static void begin_turn(kb_session *s);

static void free_ai(kb_play *p)
{
    free(p->ai);
    p->ai = NULL;
}

static uint16_t ball_bit(unsigned i) { return (uint16_t)(1u << i); }

static void aim_at_nearest(kb_play *p)
{
    uint16_t legal = kb_pool_legal_targets(&p->state, &p->world);
    if (p->challenge >= 0) {
        const kb_challenge *c = kb_challenge_get((unsigned)p->challenge);
        legal = (uint16_t)(c->targets & ~p->state.pocketed);
    }
    const kb_ball *cueb = &p->world.balls[0];
    double best = 1e9;
    for (unsigned i = 1; i < KB_MAX_BALLS; ++i) {
        const kb_ball *b = &p->world.balls[i];
        if (!(legal & ball_bit(i)) || !b->active || b->pocketed) continue;
        double dx = b->position.x - cueb->position.x, dy = b->position.y - cueb->position.y;
        double d = dx * dx + dy * dy;
        if (d < best) {
            best = d;
            p->aim = atan2(dy, dx);
        }
    }
}

static void default_cue_position(kb_play *p)
{
    double x = 0, y = p->state.kitchen ? kb_pool_head_string_y(&p->world) - 0.19 : -0.3;
    if (!kb_pool_find_placement(&p->world, p->state.kitchen, x, y, &x, &y)) {
        x = 0;
        y = -0.9;
    }
    kb_physics_ball_set(&p->world, 0, (kb_vec3){x, y, 0});
    p->place_x = x;
    p->place_y = y;
}

/* --- whole-game replay ---------------------------------------------------- */

static bool ball_same(const kb_ball *a, const kb_ball *b)
{
    return a->id == b->id && a->kind == b->kind && a->active == b->active && a->pocketed == b->pocketed &&
           a->position.x == b->position.x && a->position.y == b->position.y && a->position.z == b->position.z &&
           a->linear_velocity.x == b->linear_velocity.x && a->linear_velocity.y == b->linear_velocity.y &&
           a->linear_velocity.z == b->linear_velocity.z && a->angular_velocity.x == b->angular_velocity.x &&
           a->angular_velocity.y == b->angular_velocity.y && a->angular_velocity.z == b->angular_velocity.z &&
           a->orientation.x == b->orientation.x && a->orientation.y == b->orientation.y &&
           a->orientation.z == b->orientation.z && a->orientation.w == b->orientation.w &&
           a->sleep_ticks == b->sleep_ticks;
}

static void save_record(kb_session *s)
{
    static uint8_t bytes[KB_GAME_RECORD_MAX_SIZE];
    size_t n = 0;
    if (s->opt.persist && s->storage_open && kb_game_record_encode(&s->record, bytes, sizeof bytes, &n))
        (void)kb_storage_save_record(&s->storage, bytes, n);
}

/* Starts recording a fresh 8-ball or 9-ball rack. */
static void record_begin(kb_session *s)
{
    kb_play *p = &s->play;
    p->recording = !p->attract && p->challenge < 0 && p->type != KB_GAME_PRACTICE &&
                   kb_game_record_begin(&s->record, p->type, p->seed, p->state.player, &p->world.profile);
    p->record_cue = p->world.balls[0];
}

/* Called once a strike has been made; p->replay_start holds the world just
 * before it. */
static void record_fire(kb_session *s)
{
    kb_play *p = &s->play;
    if (!p->recording) return;
    const kb_strike_params *sp = &p->strike;
    const kb_ball *cue = &p->replay_start.balls[0];
    kb_game_record_shot *x = &p->record_shot;
    memset(x, 0, sizeof *x);
    x->angle = sp->angle;
    x->power = sp->power;
    x->tip_x = sp->tip_x;
    x->tip_y = sp->tip_y;
    x->elevation = sp->elevation;
    x->is_break = p->rec.is_break;
    x->called_pocket = p->rec.called_pocket;
    x->placed = !ball_same(cue, &p->record_cue);
    if (x->placed) {
        x->cue_x = cue->position.x;
        x->cue_y = cue->position.y;
    }
    p->record_tick = p->replay_start.tick;
}

/* Called after the shot is resolved and any ball re-spotted. */
static void record_resolve(kb_session *s, const kb_pool_result *r)
{
    kb_play *p = &s->play;
    if (!p->recording) return;
    kb_game_record_shot *x = &p->record_shot;
    uint64_t ticks = p->world.tick - p->record_tick;
    x->ticks = ticks > UINT32_MAX ? UINT32_MAX : (uint32_t)ticks;
    x->foul = (uint8_t)r->foul;
    x->continue_turn = r->continue_turn;
    x->game_over = r->game_over;
    x->winner = r->winner;
    x->scored = r->scored;
    x->state_hash = kb_game_record_state_hash(&p->world, &p->state);
    p->recording = kb_game_record_add(&s->record, x);
    p->record_cue = p->world.balls[0];
    if (p->recording) save_record(s);
}

static bool pool_state_same(const kb_pool_state *a, const kb_pool_state *b)
{
    return a->type == b->type && a->phase == b->phase && a->player == b->player && a->players == b->players &&
           a->group[0] == b->group[0] && a->group[1] == b->group[1] && a->kitchen == b->kitchen &&
           a->fouls[0] == b->fouls[0] && a->fouls[1] == b->fouls[1] && a->winner == b->winner &&
           a->shot_number == b->shot_number && a->visits[0] == b->visits[0] && a->visits[1] == b->visits[1] &&
           a->pocketed == b->pocketed;
}

/* A resumed game keeps recording when the stored replay of it reproduces the
 * save exactly; the replayed world (spin, orientation and all) is then used
 * instead of the positions-only restore. */
static void record_resume(kb_session *s, const kb_game_save *g)
{
    static uint8_t bytes[KB_GAME_RECORD_MAX_SIZE];
    static kb_physics_world w;
    kb_play *p = &s->play;
    kb_pool_state st;
    size_t n = 0;
    p->recording = false;
    if (!s->opt.persist || !s->storage_open || !kb_storage_load_record(&s->storage, bytes, sizeof bytes, &n) ||
        !kb_game_record_decode(bytes, n, &s->record) || kb_game_record_finished(&s->record) ||
        s->record.rack_seed != g->seed || s->record.type != (uint8_t)g->state.type ||
        !kb_game_record_verify(&s->record, &p->world.profile, &w, &st, NULL) || !pool_state_same(&st, &g->state))
        return;
    for (uint8_t i = 0; i < KB_MAX_BALLS; ++i) {
        bool on = w.balls[i].active && !w.balls[i].pocketed;
        if (on != g->balls[i].active || (on && (w.balls[i].position.x != g->balls[i].x ||
                                                 w.balls[i].position.y != g->balls[i].y)))
            return;
    }
    p->world = w;
    p->recording = true;
    p->record_cue = w.balls[0];
}

static void start_play(kb_session *s, kb_game_type type, bool cpu_opponent, kb_ai_level level, int challenge,
                       bool attract)
{
    kb_play *p = &s->play;
    uint8_t breaker = p->active && !attract ? (uint8_t)(1u - p->breaker) : 0;
    free_ai(p);
    memset(p, 0, sizeof *p);
    p->active = true;
    p->attract = attract;
    p->type = type;
    p->challenge = challenge;
    p->level = level;
    p->cpu[0] = attract;
    p->cpu[1] = attract || cpu_opponent;
    p->seed = rng_next(&s->rng);
    p->power = 0.45;
    p->called_pocket = -1;
    p->breaker = breaker;
    kb_physics_profile profile = s->content.physics;
    if (challenge >= 0) {
        kb_pool_init(&p->state, KB_GAME_PRACTICE);
        p->state.phase = KB_POOL_AIM;
        (void)kb_challenge_setup(kb_challenge_get((unsigned)challenge), &p->world, &profile);
        p->challenge_attempts = 1;
    } else {
        kb_physics_world_init(&p->world, &profile);
        kb_pool_init(&p->state, type);
        kb_pool_rack(&p->world, type, p->seed);
        p->state.player = breaker;
        cue(s, KB_AUDIO_CUE_RACK, attract ? 450 : 800);
        record_begin(s);
    }
    s->flash_count = 0;
    s->cam.yaw_offset = 0;
    s->cam.pitch = 0.30;
    s->cam.zoom = 1.0;
    s->cam.overhead = s->prefs.overhead_camera;
    aim_at_nearest(p);
    begin_turn(s);
    set_music(s, KB_AUDIO_MUSIC_MATCH);
}

static void reset_challenge_attempt(kb_session *s)
{
    kb_play *p = &s->play;
    kb_physics_profile profile = s->content.physics;
    (void)kb_challenge_setup(kb_challenge_get((unsigned)p->challenge), &p->world, &profile);
    kb_pool_init(&p->state, KB_GAME_PRACTICE);
    p->state.phase = KB_POOL_AIM;
    p->challenge_shots = 0;
    ++p->challenge_attempts;
    p->tip_x = p->tip_y = 0;
    aim_at_nearest(p);
    begin_turn(s);
}

static void resume_saved(kb_session *s)
{
    kb_play *p = &s->play;
    const kb_game_save *g = &s->save;
    free_ai(p);
    memset(p, 0, sizeof *p);
    p->active = true;
    p->type = g->state.type;
    p->challenge = -1;
    p->level = (kb_ai_level)g->level;
    p->cpu[1] = g->opponent == KB_OPPONENT_CPU;
    p->seed = g->seed;
    p->state = g->state;
    p->aim = g->aim;
    p->power = 0.45;
    p->called_pocket = -1;
    for (int i = 0; i < 2; ++i) {
        p->run[i] = g->runs[i];
        p->shots[i] = g->shots[i];
        p->pots[i] = g->pots[i];
        p->fouls[i] = g->fouls[i];
    }
    kb_physics_profile profile = s->content.physics;
    kb_physics_world_init(&p->world, &profile);
    kb_game_save_restore(g, &p->world);
    record_resume(s, g);
    if (p->state.phase == KB_POOL_BALL_IN_HAND || !p->world.balls[0].active) {
        if (p->state.phase != KB_POOL_BREAK) p->state.phase = KB_POOL_BALL_IN_HAND;
        default_cue_position(p);
    }
    s->cam.overhead = s->prefs.overhead_camera;
    s->cam.pitch = 0.30;
    s->cam.zoom = 1.0;
    begin_turn(s);
    set_music(s, KB_AUDIO_MUSIC_MATCH);
}

static void begin_turn(kb_session *s)
{
    kb_play *p = &s->play;
    free_ai(p);
    p->phase_t = 0;
    p->fast = false;
    p->hurry = false;
    p->call_manual = false;
    p->called_pocket = -1;
    if (p->state.phase == KB_POOL_GAME_OVER) {
        p->phase = KB_TURN_OVER;
        return;
    }
    if (p->state.phase == KB_POOL_BALL_IN_HAND &&
        (!p->world.balls[0].active || p->world.balls[0].pocketed ||
         !kb_pool_cue_placement_valid(&p->world, p->state.kitchen, p->world.balls[0].position.x,
                                      p->world.balls[0].position.y)))
        default_cue_position(p);
    if (!p->world.balls[0].active || p->world.balls[0].pocketed) default_cue_position(p);
    if (p->cpu[p->state.player]) {
        p->ai = malloc(sizeof *p->ai);
        if (!p->ai) {
            p->phase = KB_TURN_AIM;
            return;
        }
        kb_ai_level level = p->attract ? KB_AI_PRO : p->level;
        kb_ai_begin(p->ai, &p->state, &p->world, level, rng_next(&s->rng));
        p->phase = KB_TURN_THINK;
        p->think_min = 0.35 + rng_unit(&s->rng) * 0.45;
        return;
    }
    p->tip_x = p->tip_y = 0;
    p->elevation = 0;
    if (p->state.phase == KB_POOL_BREAK) p->power = 1.0; /* break at full power by default */
    if (p->state.phase == KB_POOL_BALL_IN_HAND) {
        p->place_kitchen = p->state.kitchen;
        p->place_x = p->world.balls[0].position.x;
        p->place_y = p->world.balls[0].position.y;
        p->phase = KB_TURN_PLACE;
        return;
    }
    aim_at_nearest(p);
    p->phase = KB_TURN_AIM;
}

static void start_stroke(kb_session *s, kb_strike_params sp)
{
    kb_play *p = &s->play;
    p->strike = sp;
    p->aim = sp.angle;
    p->power = sp.power;
    p->phase = KB_TURN_STROKE;
    p->phase_t = 0;
    if (s->prefs.reduced_motion) p->phase_t = 10.0;
}

static uint8_t called_for_shot(const kb_play *p)
{
    return p->called_pocket >= 0 ? (uint8_t)p->called_pocket : KB_POOL_NO_POCKET;
}

static void fire(kb_session *s)
{
    kb_play *p = &s->play;
    const kb_strike_params *sp = &p->strike;
    p->replay_start = p->world;
    p->replay_strike = *sp;
    if (p->type == KB_GAME_PRACTICE && p->challenge < 0) {
        p->undo_world = p->world;
        p->undo_state = p->state;
        p->can_undo = true;
    }
    kb_pool_shot_begin(&p->rec, &p->state, &p->world, called_for_shot(p));
    p->strike.is_break = p->rec.is_break;
    p->replay_strike.is_break = p->rec.is_break;
    if (!(sp->is_break ? kb_strike_break : kb_strike)(&p->world, sp->angle, clampd(sp->power, 0.02, 1.0), sp->tip_x,
                                                      sp->tip_y, sp->elevation)) {
        begin_turn(s);
        return;
    }
    kb_audio_runtime_add_strike(&s->aframe, &p->world, p->state.phase == KB_POOL_BREAK);
    record_fire(s);
    p->phase = KB_TURN_MOVING;
    p->phase_t = 0;
    p->accum = 0;
    p->have_result = false;
    if (!p->attract) ++p->shots[p->state.player];
    if (p->challenge >= 0) ++p->challenge_shots;
}

static void human_fire(kb_session *s)
{
    kb_play *p = &s->play;
    if (p->phase != KB_TURN_AIM) return;
    kb_strike_params sp = {p->aim, clampd(p->power, 0.03, 1.0), p->tip_x, p->tip_y, p->elevation, false};
    start_stroke(s, sp);
}

static void add_flash(kb_session *s, uint8_t pocket)
{
    double x = 0, y = 0;
    (void)kb_table_pocket_center(pocket, s->play.world.profile.table_half_width,
                                 s->play.world.profile.table_half_length, &x, &y);
    if (s->flash_count >= KB_SCENE_MAX_FLASHES) {
        memmove(&s->flashes[0], &s->flashes[1], sizeof s->flashes[0] * (KB_SCENE_MAX_FLASHES - 1));
        s->flash_count = KB_SCENE_MAX_FLASHES - 1;
    }
    s->flashes[s->flash_count++] = (kb_scene_flash){(float)x, (float)y, 0.0f};
}

static unsigned popcount16(uint16_t v)
{
    unsigned n = 0;
    for (; v; v &= (uint16_t)(v - 1u)) ++n;
    return n;
}

static const char *group_name(kb_group g) { return g == KB_GROUP_SOLIDS ? "solids" : "stripes"; }

static void finish_game_stats(kb_session *s, uint8_t winner)
{
    kb_play *p = &s->play;
    if (p->attract || p->challenge >= 0 || p->type == KB_GAME_PRACTICE) return;
    if (p->cpu[1]) {
        int g = p->type == KB_GAME_NINE_BALL ? 1 : 0;
        ++s->stats.played[g][p->level];
        if (winner == 0) {
            ++s->stats.won[g][p->level];
            ++s->stats.win_streak;
            if (s->stats.win_streak > s->stats.best_streak) s->stats.best_streak = s->stats.win_streak;
        } else {
            s->stats.win_streak = 0;
        }
    } else {
        ++s->stats.local_games;
    }
    save_stats(s);
}

static void resolve_challenge(kb_session *s, const kb_pool_result *r)
{
    kb_play *p = &s->play;
    const kb_challenge *c = kb_challenge_get((unsigned)p->challenge);
    bool failed = false;
    const char *why = "";
    if (p->rec.cue_pocketed) {
        failed = true;
        why = "The cue ball went down.";
    }
    uint16_t other = (uint16_t)(p->rec.pocketed & ~c->targets);
    if (!failed && c->fail_on_other && other) {
        failed = true;
        why = "Only the target ball may drop.";
    }
    if (!failed && c->pocket >= 0)
        for (unsigned i = 1; i < KB_MAX_BALLS; ++i)
            if ((p->rec.pocketed & c->targets & ball_bit(i)) && p->rec.pocket_of[i] != (uint8_t)c->pocket) {
                failed = true;
                why = "Wrong pocket.";
            }
    bool done = (p->state.pocketed & c->targets) == c->targets;
    if (!failed && done) {
        p->challenge_won = true;
        p->challenge_stars = kb_challenge_stars(c, p->challenge_shots);
        unsigned idx = (unsigned)p->challenge;
        if (idx < KB_CHALLENGE_SLOTS && p->challenge_stars > s->stats.stars[idx]) {
            s->stats.stars[idx] = p->challenge_stars;
            save_stats(s);
        }
        p->state.phase = KB_POOL_GAME_OVER;
        p->phase = KB_TURN_SETTLE;
        p->phase_t = 0;
        banner(s, "Challenge complete!", p->challenge_stars == 3 ? "Three stars." : "Try for fewer shots.",
               kb_rgb(240, 200, 90), 2.5);
        cue(s, KB_AUDIO_CUE_WIN, 1000);
        cue(s, KB_AUDIO_CUE_APPLAUSE, p->challenge_stars == 3 ? 900 : 650);
        return;
    }
    if (!failed && p->challenge_shots >= c->limit) {
        failed = true;
        why = "Out of shots.";
    }
    if (failed) {
        banner(s, "Missed", why, kb_rgb(230, 110, 90), 1.8);
        cue(s, KB_AUDIO_CUE_FOUL, 800);
        p->phase = KB_TURN_SETTLE;
        p->phase_t = 0;
        p->challenge_won = false;
        p->state.phase = KB_POOL_GAME_OVER; /* marks the attempt as finished */
        return;
    }
    (void)r;
    if (p->state.phase == KB_POOL_BALL_IN_HAND) p->state.phase = KB_POOL_AIM;
    p->phase = KB_TURN_SETTLE;
    p->phase_t = 0;
}

static void resolve_shot(kb_session *s)
{
    kb_play *p = &s->play;
    uint8_t shooter = p->state.player;
    kb_pool_result r;
    bool was_break = p->rec.is_break;
    if (!kb_pool_resolve(&p->state, &p->rec, &r)) {
        p->phase = KB_TURN_OVER;
        return;
    }
    p->last = r;
    p->have_result = true;
    if (was_break && p->power > 0.6) p->power = 0.5;
    p->have_replay = true;
    if (r.respot_ball != KB_POOL_NO_BALL) (void)kb_pool_spot_ball(&p->world, r.respot_ball);
    record_resolve(s, &r);
    unsigned scored = popcount16(r.scored);
    unsigned down = popcount16(p->rec.pocketed);
    if (!p->attract) {
        p->pots[shooter] += scored;
        if (r.foul) ++p->fouls[shooter];
        if (r.continue_turn && scored) {
            p->run[shooter] += scored;
            if (p->run[shooter] > p->best_run[shooter]) p->best_run[shooter] = p->run[shooter];
        } else {
            p->run[shooter] = 0;
        }
        if (!p->cpu[shooter]) {
            ++s->stats.shots;
            s->stats.pots += scored;
            if (r.foul) ++s->stats.fouls;
            if (p->best_run[shooter] > s->stats.best_run) s->stats.best_run = p->best_run[shooter];
        }
    }
    /* A shot worth watching again. */
    p->great_shot = !r.foul && (down >= 2 || (p->rec.cue_cushions_before_contact > 0 && scored) ||
                                (scored && p->rec.contacts >= 3 && !was_break));
    if (p->challenge >= 0) {
        resolve_challenge(s, &r);
        return;
    }
    const char *who = kb_ses_player_name(s, p->state.player);
    char sub[112];
    sub[0] = 0;
    if (r.game_over) {
        const char *winner = kb_ses_player_name(s, r.winner);
        switch (r.event) {
        case KB_POOL_EVENT_LOSS_EARLY_EIGHT: (void)snprintf(sub, sizeof sub, "The 8 went down early."); break;
        case KB_POOL_EVENT_LOSS_EIGHT_FOUL: (void)snprintf(sub, sizeof sub, "Fouled while potting the 8."); break;
        case KB_POOL_EVENT_LOSS_EIGHT_WRONG_POCKET: (void)snprintf(sub, sizeof sub, "The 8 dropped in the wrong pocket."); break;
        case KB_POOL_EVENT_LOSS_THREE_FOULS: (void)snprintf(sub, sizeof sub, "Three fouls in a row."); break;
        case KB_POOL_EVENT_WIN_BREAK_NINE: (void)snprintf(sub, sizeof sub, "The 9 on the break!"); break;
        case KB_POOL_EVENT_RACK_CLEARED: (void)snprintf(sub, sizeof sub, "Rack cleared in %u shots.", p->shots[0]); break;
        default:
            (void)snprintf(sub, sizeof sub, "%s potted the %s.", winner, p->type == KB_GAME_NINE_BALL ? "9" : "8");
            break;
        }
        char title[64];
        if (r.event == KB_POOL_EVENT_RACK_CLEARED) (void)snprintf(title, sizeof title, "Rack cleared!");
        else if (!p->attract && (p->cpu[0] || p->cpu[1])) (void)snprintf(title, sizeof title, "%s", r.winner == 0 ? "You win!" : "You lose");
        else (void)snprintf(title, sizeof title, "%s wins!", winner);
        banner(s, title, sub, r.winner == 0 || !p->cpu[1] ? kb_rgb(240, 200, 90) : kb_rgb(230, 110, 90), 3.0);
        bool lost_to_cpu = !p->attract && p->cpu[1] && r.winner == 1;
        cue(s, lost_to_cpu ? KB_AUDIO_CUE_LOSS : KB_AUDIO_CUE_WIN, 1000);
        if (!lost_to_cpu && !p->attract) cue(s, KB_AUDIO_CUE_APPLAUSE, 900);
        if (r.event == KB_POOL_EVENT_RACK_CLEARED) {
            ++s->stats.practice_racks;
            if (s->stats.practice_best == 0 || p->shots[0] < s->stats.practice_best) s->stats.practice_best = p->shots[0];
            save_stats(s);
        }
        finish_game_stats(s, r.winner);
        clear_saved_game(s);
        p->phase = KB_TURN_SETTLE;
        p->phase_t = 0;
        return;
    }
    if (r.foul != KB_POOL_FOUL_NONE) {
        const char *bih = r.kitchen ? "ball in hand behind the line" : "ball in hand";
        if (p->type == KB_GAME_PRACTICE) (void)snprintf(sub, sizeof sub, "Place the cue ball anywhere.");
        else (void)snprintf(sub, sizeof sub, "%s has %s.", who, bih);
        if (p->type == KB_GAME_NINE_BALL && p->state.fouls[shooter] == 2)
            (void)snprintf(sub + strlen(sub), sizeof sub - strlen(sub), " Two fouls: one more loses.");
        banner(s, kb_pool_foul_text(r.foul), sub, kb_rgb(230, 110, 90), 2.4);
        cue(s, r.foul == KB_POOL_FOUL_SCRATCH ? KB_AUDIO_CUE_SCRATCH : KB_AUDIO_CUE_FOUL, 1000);
    } else if (r.event == KB_POOL_EVENT_GROUP_ASSIGNED) {
        (void)snprintf(sub, sizeof sub, "%s takes %s.", kb_ses_player_name(s, shooter), group_name(r.assigned));
        banner(s, r.assigned == KB_GROUP_SOLIDS ? "Solids" : "Stripes", sub, kb_rgb(240, 220, 170), 2.0);
    } else if (r.event == KB_POOL_EVENT_EIGHT_RESPOTTED) {
        banner(s, "8 on the break", "The 8 is spotted again.", kb_rgb(240, 220, 170), 2.0);
    } else if (p->great_shot && scored) {
        banner(s, down >= 3 ? "Superb!" : "Great shot!", p->attract ? "" : "Press R for an instant replay.",
               kb_rgb(240, 200, 90), 2.2);
        if (!p->attract) cue(s, KB_AUDIO_CUE_APPLAUSE, down >= 3 ? 750 : 550);
    } else if (was_break && scored) {
        banner(s, "Nice break", "", kb_rgb(240, 220, 170), 1.4);
    } else if (!r.continue_turn && p->state.players > 1) {
        (void)snprintf(sub, sizeof sub, "%s to shoot.", who);
        banner(s, "", sub, kb_rgb(236, 232, 222), 1.4);
        cue(s, KB_AUDIO_CUE_TURN, 900);
    }
    save_game(s);
    p->phase = KB_TURN_SETTLE;
    p->phase_t = 0;
}

static void end_settle(kb_session *s)
{
    kb_play *p = &s->play;
    if (p->challenge >= 0 && p->state.phase == KB_POOL_GAME_OVER) {
        if (p->challenge_won) {
            p->phase = KB_TURN_OVER;
            push(s, KB_SCREEN_GAME_OVER);
            return;
        }
        reset_challenge_attempt(s);
        return;
    }
    if (p->state.phase == KB_POOL_GAME_OVER) {
        p->phase = KB_TURN_OVER;
        if (p->attract) {
            start_play(s, p->type == KB_GAME_EIGHT_BALL ? KB_GAME_NINE_BALL : KB_GAME_EIGHT_BALL, true, KB_AI_PRO, -1,
                       true);
            return;
        }
        if (p->type == KB_GAME_PRACTICE) {
            /* Practice simply re-racks. */
            start_play(s, KB_GAME_PRACTICE, false, p->level, -1, false);
            return;
        }
        push(s, KB_SCREEN_GAME_OVER);
        return;
    }
    begin_turn(s);
}

static void step_world(kb_session *s, kb_physics_world *w, bool record)
{
    kb_play *p = &s->play;
    if (!kb_physics_step(w)) return;
    if (record) kb_pool_shot_record(&p->rec, w);
    kb_audio_runtime_add_world_events(&s->aframe, w);
    for (uint32_t i = 0; i < w->event_count; ++i)
        if (w->events[i].kind == KB_EVENT_POCKET && w->events[i].ball_b < KB_POCKET_COUNT) add_flash(s, w->events[i].ball_b);
}

static void update_cpu(kb_session *s, double dt)
{
    kb_play *p = &s->play;
    switch (p->phase) {
    case KB_TURN_THINK:
        p->phase_t += dt;
        if (p->ai && kb_ai_step(p->ai, p->hurry ? 16 : 4) && (p->hurry || p->phase_t >= p->think_min)) {
            p->ai_shot = kb_ai_result(p->ai);
            free_ai(p);
            p->from_aim = p->aim;
            p->from_power = p->power;
            p->phase_t = 0;
            if (p->ai_shot.place_cue) {
                p->from_place[0] = p->world.balls[0].position.x;
                p->from_place[1] = p->world.balls[0].position.y;
                p->phase = KB_TURN_CPU_PLACE;
            } else {
                p->phase = KB_TURN_CPU_AIM;
            }
            if (p->ai_shot.pocket >= 0 && kb_pool_on_eight(&p->state, &p->world)) p->called_pocket = p->ai_shot.pocket;
        } else if (!p->ai) {
            p->phase = KB_TURN_AIM;
        }
        break;
    case KB_TURN_CPU_PLACE: {
        p->phase_t += dt * (p->hurry ? 3.0 : 1.0);
        double t = clampd(p->phase_t / 0.6, 0, 1), e = t * t * (3 - 2 * t);
        double x = p->from_place[0] + (p->ai_shot.cue_x - p->from_place[0]) * e;
        double y = p->from_place[1] + (p->ai_shot.cue_y - p->from_place[1]) * e;
        kb_physics_ball_set(&p->world, 0, (kb_vec3){x, y, 0});
        if (t >= 1) {
            if (p->state.phase == KB_POOL_BALL_IN_HAND) p->state.phase = KB_POOL_AIM;
            p->phase = KB_TURN_CPU_AIM;
            p->phase_t = 0;
        }
        break;
    }
    case KB_TURN_CPU_AIM: {
        p->phase_t += dt * (p->hurry ? 3.0 : 1.0);
        double t = clampd(p->phase_t / 0.7, 0, 1), e = t * t * (3 - 2 * t);
        double delta = wrap_angle(p->ai_shot.angle - p->from_aim);
        p->aim = p->from_aim + delta * e;
        p->power = p->from_power + (p->ai_shot.power - p->from_power) * e;
        p->tip_x = p->ai_shot.tip_x * e;
        p->tip_y = p->ai_shot.tip_y * e;
        if (t >= 1 && p->phase_t > 0.95) {
            kb_strike_params sp = {p->ai_shot.angle, p->ai_shot.power, p->ai_shot.tip_x, p->ai_shot.tip_y,
                                   p->ai_shot.elevation, false};
            start_stroke(s, sp);
        }
        break;
    }
    default: break;
    }
}

static void update_play(kb_session *s, double dt)
{
    kb_play *p = &s->play;
    if (!p->active) return;
    if (p->replaying) {
        p->replay_accum += dt;
        unsigned steps = 0;
        while (p->replay_accum >= STEP && steps++ < 64) {
            p->replay_accum -= STEP;
            step_world(s, &p->replay_world, false);
        }
        if (kb_physics_all_sleeping(&p->replay_world)) {
            p->replay_t += dt;
            if (p->replay_t > 1.0) p->replaying = false;
        }
        return;
    }
    switch (p->phase) {
    case KB_TURN_THINK:
    case KB_TURN_CPU_PLACE:
    case KB_TURN_CPU_AIM: update_cpu(s, dt); break;
    case KB_TURN_STROKE:
        p->phase_t += dt;
        if (p->phase_t >= STROKE_SECONDS) fire(s);
        break;
    case KB_TURN_MOVING: {
        p->phase_t += dt;
        p->accum += dt * (p->fast ? 5.0 : 1.0);
        unsigned steps = 0, max = p->fast ? 200u : 48u;
        if (p->skip) {
            /* run the shot out now: up to 20 s of play in this update */
            p->accum = STEP * KB_PHYSICS_HZ * 20.0;
            max = KB_PHYSICS_HZ * 20u;
        }
        while (p->accum >= STEP && steps++ < max) {
            p->accum -= STEP;
            step_world(s, &p->world, true);
            if (kb_physics_all_sleeping(&p->world)) {
                p->accum = 0;
                break;
            }
        }
        if (p->accum > 0.25) p->accum = 0.25;
        if (kb_physics_all_sleeping(&p->world) || p->phase_t > 45.0) {
            p->skip = false;
            resolve_shot(s);
        }
        break;
    }
    case KB_TURN_SETTLE:
        p->phase_t += dt;
        if (p->phase_t >= (p->state.phase == KB_POOL_GAME_OVER ? 1.6 : SETTLE_SECONDS)) end_settle(s);
        break;
    default: break;
    }
}

/* --- camera ------------------------------------------------------------ */

static void centroid_of_motion(const kb_physics_world *w, double out[3], bool *any)
{
    double sx = 0, sy = 0;
    unsigned n = 0;
    for (unsigned i = 0; i < KB_MAX_BALLS; ++i) {
        const kb_ball *b = &w->balls[i];
        if (!b->active || b->pocketed) continue;
        if (fabs(b->linear_velocity.x) + fabs(b->linear_velocity.y) < 0.01) continue;
        sx += b->position.x;
        sy += b->position.y;
        ++n;
    }
    *any = n > 0;
    out[0] = n ? sx / n : 0;
    out[1] = n ? sy / n : 0;
    out[2] = 0;
}

static void overhead_view(kb_session *s, double eye[3], double target[3], double up[3], float *fov)
{
    double aspect = s->height ? (double)s->width / (double)s->height : 1.6;
    const kb_physics_profile *pr = &s->content.physics;
    double half_long = pr->table_half_length + 0.19, half_short = pr->table_half_width + 0.19;
    double f = 0.55, t = tan(f * 0.5);
    bool landscape = aspect >= 1.0;
    double need_v = landscape ? half_short : half_long, need_h = landscape ? half_long : half_short;
    double h = fmax(need_v / t, need_h / (t * aspect)) * 1.04;
    eye[0] = 0;
    eye[1] = landscape ? 0 : -0.001;
    eye[2] = h;
    target[0] = target[1] = target[2] = 0;
    up[0] = landscape ? -1 : 0;
    up[1] = landscape ? 0 : 1;
    up[2] = 0;
    *fov = (float)f;
}

static void desired_camera(kb_session *s)
{
    kb_cam *c = &s->cam;
    kb_play *p = &s->play;
    kb_session_screen_id top = kb_ses_top(s);
    c->want_up[0] = c->want_up[1] = 0;
    c->want_up[2] = 1;
    c->want_fov = 0.78f;
    bool in_game = p->active && (top == KB_SCREEN_GAME || top == KB_SCREEN_PAUSE || top == KB_SCREEN_GAME_OVER ||
                                 top == KB_SCREEN_ATTRACT || top == KB_SCREEN_HELP || top == KB_SCREEN_SETTINGS);
    if (!in_game) {
        double a = s->orbit;
        c->want_eye[0] = 3.3 * sin(a);
        c->want_eye[1] = -3.3 * cos(a);
        c->want_eye[2] = 1.7;
        c->want_target[0] = c->want_target[1] = c->want_target[2] = 0;
        return;
    }
    const kb_physics_world *w = p->replaying ? &p->replay_world : &p->world;
    const kb_ball *cb = &w->balls[0];
    double cx = cb->position.x, cy = cb->position.y;
    bool moving = p->replaying || p->phase == KB_TURN_MOVING || p->phase == KB_TURN_SETTLE || p->phase == KB_TURN_OVER;
    if (p->attract && !moving) {
        double a = s->orbit * 1.4;
        c->want_eye[0] = 2.6 * sin(a);
        c->want_eye[1] = -2.6 * cos(a);
        c->want_eye[2] = 1.6;
        c->want_target[0] = c->want_target[1] = c->want_target[2] = 0;
        return;
    }
    if (c->overhead) {
        float fov;
        overhead_view(s, c->want_eye, c->want_target, c->want_up, &fov);
        c->want_fov = fov;
        return;
    }
    if (p->phase == KB_TURN_PLACE || p->phase == KB_TURN_CPU_PLACE) {
        double yaw = p->aim + c->yaw_offset;
        double d = 1.7 * c->zoom;
        c->want_eye[0] = cx - cos(yaw) * d * 0.45;
        c->want_eye[1] = cy - sin(yaw) * d * 0.45;
        c->want_eye[2] = d * 0.9;
        c->want_target[0] = cx;
        c->want_target[1] = cy;
        c->want_target[2] = 0;
        return;
    }
    if (moving) {
        bool any = false;
        double m[3];
        centroid_of_motion(w, m, &any);
        double yaw = p->replaying ? p->replay_strike.angle : p->strike.angle;
        double base_x = p->replay_start.balls[0].position.x, base_y = p->replay_start.balls[0].position.y;
        if (!p->replaying) {
            base_x = cx;
            base_y = cy;
        }
        double tx = any ? m[0] * 0.65 : base_x * 0.5, ty = any ? m[1] * 0.65 : base_y * 0.5;
        double d = 2.3 * c->zoom;
        c->want_target[0] = tx;
        c->want_target[1] = ty;
        c->want_target[2] = 0;
        c->want_eye[0] = tx - cos(yaw + c->yaw_offset) * d * 0.62;
        c->want_eye[1] = ty - sin(yaw + c->yaw_offset) * d * 0.62;
        c->want_eye[2] = d * 0.78;
        return;
    }
    /* Behind the cue ball, looking along the aim. */
    double yaw = p->aim + c->yaw_offset;
    double pitch = clampd(c->pitch, 0.08, 1.35), d = 0.95 * c->zoom;
    {
        /* Look over the rail when the cue ball is close to a cushion. */
        double bx = -cos(yaw), by = -sin(yaw), back = 1e9;
        double hw = w->profile.table_half_width, hl = w->profile.table_half_length;
        if (fabs(bx) > 1e-6) back = fmin(back, ((bx > 0 ? hw : -hw) - cx) / bx);
        if (fabs(by) > 1e-6) back = fmin(back, ((by > 0 ? hl : -hl) - cy) / by);
        double hd = d * cos(pitch);
        if (back < hd) {
            double need = atan(0.045 / fmax(back, 0.004));
            pitch = fmax(pitch, fmin(need, 1.3));
        }
    }
    c->want_eye[0] = cx - cos(yaw) * d * cos(pitch);
    c->want_eye[1] = cy - sin(yaw) * d * cos(pitch);
    c->want_eye[2] = 0.03 + d * sin(pitch);
    c->want_target[0] = cx + cos(p->aim) * 0.45;
    c->want_target[1] = cy + sin(p->aim) * 0.45;
    c->want_target[2] = 0.0;
}

static void update_camera(kb_session *s, double dt)
{
    kb_cam *c = &s->cam;
    desired_camera(s);
    bool snap = !c->init || s->prefs.reduced_motion;
    kb_play *p = &s->play;
    double k = p->phase == KB_TURN_MOVING || p->replaying ? 2.2 : 7.0;
    if (p->phase == KB_TURN_AIM || p->phase == KB_TURN_CPU_AIM) k = 12.0;
    double a = snap ? 1.0 : 1.0 - exp(-dt * k);
    for (int i = 0; i < 3; ++i) {
        c->eye[i] += (c->want_eye[i] - c->eye[i]) * a;
        c->target[i] += (c->want_target[i] - c->target[i]) * a;
        c->up[i] += (c->want_up[i] - c->up[i]) * a;
    }
    c->fov += (c->want_fov - c->fov) * (float)a;
    double ul = sqrt(c->up[0] * c->up[0] + c->up[1] * c->up[1] + c->up[2] * c->up[2]);
    if (ul < 0.2) {
        c->up[0] = c->want_up[0];
        c->up[1] = c->want_up[1];
        c->up[2] = c->want_up[2];
    }
    /* Keep the camera above the cloth and out of the rails. */
    if (c->eye[2] < 0.06) c->eye[2] = 0.06;
    c->init = true;
}

/* --- input ------------------------------------------------------------- */

static bool table_point(kb_session *s, double px, double py, double out[2])
{
    kb_scene_view v;
    memset(&v, 0, sizeof v);
    for (int i = 0; i < 3; ++i) {
        v.eye[i] = s->cam.eye[i];
        v.target[i] = s->cam.target[i];
        v.up[i] = s->cam.up[i];
    }
    v.fov_y = s->cam.fov;
    double w[3];
    if (!s->width || !s->height ||
        !kb_scene_unproject(&v, s->width, s->height, px, py, s->content.physics.ball_radius, w))
        return false;
    out[0] = w[0];
    out[1] = w[1];
    return true;
}

static void open_game_over_choice(kb_session *s, int item);

static void start_setup(kb_session *s, kb_game_type type)
{
    s->setup_game = type == KB_GAME_NINE_BALL ? 1 : 0;
    s->setup_opponent = s->prefs.opponent;
    s->setup_level = s->prefs.difficulty;
    push(s, KB_SCREEN_SETUP);
    s->sel[KB_SCREEN_SETUP] = 3;
}

static void begin_from_setup(kb_session *s)
{
    s->prefs.game = (uint8_t)(s->setup_game ? KB_GAME_NINE_BALL : KB_GAME_EIGHT_BALL);
    s->prefs.opponent = (uint8_t)s->setup_opponent;
    s->prefs.difficulty = (uint8_t)s->setup_level;
    save_prefs(s);
    clear_saved_game(s);
    s->play.active = false;
    start_play(s, s->setup_game ? KB_GAME_NINE_BALL : KB_GAME_EIGHT_BALL, s->setup_opponent == KB_OPPONENT_CPU,
               (kb_ai_level)s->setup_level, -1, false);
    reset_to(s, KB_SCREEN_GAME);
    cue(s, KB_AUDIO_CUE_UI_CONFIRM, 900);
}

static void leave_to_title(kb_session *s)
{
    kb_play *p = &s->play;
    if (saveable(s) && p->phase != KB_TURN_MOVING && p->phase != KB_TURN_STROKE) save_game(s);
    free_ai(p);
    p->active = false;
    reset_to(s, KB_SCREEN_TITLE);
    set_music(s, KB_AUDIO_MUSIC_TITLE);
    s->idle = 0;
}

static void activate_menu(kb_session *s, kb_session_screen_id screen, int item)
{
    const char *items[12];
    int n = 0;
    kb_ses_menu_items(s, screen, items, &n, 12);
    if (item < 0 || item >= n) return;
    const char *name = items[item];
    cue(s, KB_AUDIO_CUE_UI_CONFIRM, 850);
    if (screen == KB_SCREEN_TITLE) {
        if (!strcmp(name, "Continue")) {
            resume_saved(s);
            reset_to(s, KB_SCREEN_GAME);
        } else if (!strcmp(name, "Play 8-Ball")) {
            start_setup(s, KB_GAME_EIGHT_BALL);
        } else if (!strcmp(name, "Play 9-Ball")) {
            start_setup(s, KB_GAME_NINE_BALL);
        } else if (!strcmp(name, "Practice")) {
            start_play(s, KB_GAME_PRACTICE, false, KB_AI_AMATEUR, -1, false);
            reset_to(s, KB_SCREEN_GAME);
        } else if (!strcmp(name, "Trick Shots")) {
            push(s, KB_SCREEN_CHALLENGES);
            s->sel[KB_SCREEN_CHALLENGES] = s->challenge_sel;
        } else if (!strcmp(name, "Statistics")) {
            push(s, KB_SCREEN_STATS);
        } else if (!strcmp(name, "Settings")) {
            push(s, KB_SCREEN_SETTINGS);
        } else if (!strcmp(name, "How to Play")) {
            push(s, KB_SCREEN_HELP);
        } else if (!strcmp(name, "Quit")) {
            s->quit = true;
        }
        return;
    }
    if (screen == KB_SCREEN_PAUSE) {
        if (!strcmp(name, "Resume")) pop(s);
        else if (!strcmp(name, "Restart")) {
            kb_play *p = &s->play;
            if (p->challenge >= 0) {
                p->challenge_attempts = 0;
                reset_challenge_attempt(s);
            } else {
                bool cpu = p->cpu[1];
                kb_game_type t = p->type;
                kb_ai_level lv = p->level;
                p->active = false;
                clear_saved_game(s);
                start_play(s, t, cpu, lv, -1, false);
            }
            reset_to(s, KB_SCREEN_GAME);
        } else if (!strcmp(name, "Settings")) push(s, KB_SCREEN_SETTINGS);
        else if (!strcmp(name, "How to Play")) push(s, KB_SCREEN_HELP);
        else if (!strcmp(name, "Main Menu")) leave_to_title(s);
        else if (!strcmp(name, "Quit Game")) {
            if (saveable(s)) save_game(s);
            s->quit = true;
        }
        return;
    }
    if (screen == KB_SCREEN_GAME_OVER) {
        open_game_over_choice(s, item);
        return;
    }
    if (screen == KB_SCREEN_SETUP) {
        if (item == 3) begin_from_setup(s);
        else if (item == 4) pop(s);
        else {
            s->sel[KB_SCREEN_SETUP] = item;
        }
    }
}

static void start_replay(kb_session *s)
{
    kb_play *p = &s->play;
    if (!p->have_replay) return;
    p->replay_world = p->replay_start;
    const kb_strike_params *sp = &p->replay_strike;
    if (!(sp->is_break ? kb_strike_break : kb_strike)(&p->replay_world, sp->angle, clampd(sp->power, 0.02, 1.0),
                                                      sp->tip_x, sp->tip_y, sp->elevation))
        return;
    kb_audio_runtime_add_strike(&s->aframe, &p->replay_world, false);
    p->replaying = true;
    p->replay_accum = 0;
    p->replay_t = 0;
    banner(s, "Replay", "", kb_rgb(150, 210, 240), 1.2);
}

static void open_game_over_choice(kb_session *s, int item)
{
    kb_play *p = &s->play;
    if (p->challenge >= 0) {
        int c = p->challenge;
        if (item == 0) {
            int next = (c + 1) % (int)kb_challenge_count();
            s->challenge_sel = next;
            start_play(s, KB_GAME_PRACTICE, false, KB_AI_AMATEUR, next, false);
            reset_to(s, KB_SCREEN_GAME);
        } else if (item == 1) {
            start_play(s, KB_GAME_PRACTICE, false, KB_AI_AMATEUR, c, false);
            reset_to(s, KB_SCREEN_GAME);
        } else if (item == 2) {
            leave_to_title(s);
            push(s, KB_SCREEN_CHALLENGES);
            s->sel[KB_SCREEN_CHALLENGES] = c;
        } else {
            leave_to_title(s);
        }
        return;
    }
    const char *items[4];
    int n = 0;
    kb_ses_menu_items(s, KB_SCREEN_GAME_OVER, items, &n, 4);
    if (item >= n) return;
    if (!strcmp(items[item], "Rematch")) {
        start_play(s, p->type, p->cpu[1], p->level, -1, false);
        reset_to(s, KB_SCREEN_GAME);
    } else if (!strcmp(items[item], "Watch Replay")) {
        start_replay(s);
    } else {
        leave_to_title(s);
    }
}

static int menu_count(kb_session *s, kb_session_screen_id screen)
{
    const char *items[12];
    int n = 0;
    if (screen == KB_SCREEN_SETTINGS) return SET_COUNT;
    if (screen == KB_SCREEN_CHALLENGES) return (int)kb_challenge_count() + 1;
    kb_ses_menu_items(s, screen, items, &n, 12);
    return n;
}

static void menu_move(kb_session *s, kb_session_screen_id screen, int dir)
{
    int n = menu_count(s, screen);
    if (n <= 0) return;
    s->sel[screen] = (s->sel[screen] + dir + n) % n;
    if (screen == KB_SCREEN_CHALLENGES && s->sel[screen] < (int)kb_challenge_count()) s->challenge_sel = s->sel[screen];
    cue(s, KB_AUDIO_CUE_UI_MOVE, 700);
}

static void setup_adjust(kb_session *s, int dir)
{
    int row = s->sel[KB_SCREEN_SETUP];
    if (row == 0) s->setup_game = !s->setup_game;
    else if (row == 1) s->setup_opponent = !s->setup_opponent;
    else if (row == 2) s->setup_level = (s->setup_level + dir + KB_AI_LEVEL_COUNT) % KB_AI_LEVEL_COUNT;
    else return;
    cue(s, KB_AUDIO_CUE_UI_MOVE, 800);
}

static void back(kb_session *s)
{
    kb_session_screen_id top = kb_ses_top(s);
    cue(s, KB_AUDIO_CUE_UI_BACK, 800);
    if (top == KB_SCREEN_TITLE) return;
    if (top == KB_SCREEN_GAME_OVER) {
        if (s->play.replaying) {
            s->play.replaying = false;
            return;
        }
        leave_to_title(s);
        return;
    }
    pop(s);
}

static void menu_key(kb_session *s, uint32_t key)
{
    kb_session_screen_id top = kb_ses_top(s);
    switch (key) {
    case KB_KEY_UP:
    case 'w':
        if (top == KB_SCREEN_HELP) break;
        menu_move(s, top, -1);
        break;
    case KB_KEY_DOWN:
    case 's':
        if (top == KB_SCREEN_HELP) break;
        menu_move(s, top, 1);
        break;
    case KB_KEY_LEFT:
    case KB_KEY_RIGHT:
    case 'a':
    case 'd': {
        int dir = key == KB_KEY_LEFT || key == 'a' ? -1 : 1;
        if (top == KB_SCREEN_SETTINGS) adjust_setting(s, s->sel[top], dir);
        else if (top == KB_SCREEN_SETUP) setup_adjust(s, dir);
        else if (top == KB_SCREEN_HELP) {
            s->help_page = (s->help_page + dir + kb_ui_help_pages()) % kb_ui_help_pages();
            cue(s, KB_AUDIO_CUE_UI_MOVE, 700);
        }
        break;
    }
    case KB_KEY_ENTER:
    case KB_KEY_SPACE:
        if (top == KB_SCREEN_SETTINGS) {
            if (s->sel[top] == SET_BACK) back(s);
            else adjust_setting(s, s->sel[top], 1);
        } else if (top == KB_SCREEN_CHALLENGES) {
            int i = s->sel[top];
            if (i >= (int)kb_challenge_count()) back(s);
            else {
                s->challenge_sel = i;
                start_play(s, KB_GAME_PRACTICE, false, KB_AI_AMATEUR, i, false);
                reset_to(s, KB_SCREEN_GAME);
                cue(s, KB_AUDIO_CUE_UI_CONFIRM, 900);
            }
        } else if (top == KB_SCREEN_SETUP && s->sel[top] < 3) {
            setup_adjust(s, 1);
        } else if (top == KB_SCREEN_HELP || top == KB_SCREEN_STATS) {
            back(s);
        } else {
            activate_menu(s, top, s->sel[top]);
        }
        break;
    case KB_KEY_ESCAPE:
    case KB_KEY_BACKSPACE:
        if (top == KB_SCREEN_PAUSE) pop(s);
        else back(s);
        break;
    case 'q':
        if (top == KB_SCREEN_TITLE || top == KB_SCREEN_PAUSE) {
            if (top == KB_SCREEN_PAUSE && saveable(s)) save_game(s);
            s->quit = true;
        }
        break;
    case 'r':
        if (top == KB_SCREEN_GAME_OVER && s->play.have_replay && s->play.challenge < 0) start_replay(s);
        break;
    default: break;
    }
}

/* Sets the shot power, ticking softly at every tenth so it can be felt. */
static void set_power(kb_session *s, double power)
{
    s->play.power = clampd(power, 0.03, 1.0);
    int step = (int)floor(s->play.power * 10.0 + 1e-9);
    if (step != s->power_step) {
        s->power_step = step;
        cue(s, KB_AUDIO_CUE_POWER_TICK, (uint16_t)(450 + 50 * (step > 10 ? 10 : step)));
    }
}

static int held_class(uint32_t key)
{
    switch (key) {
    case KB_KEY_LEFT: case 'a': return KB_HELD_LEFT;
    case KB_KEY_RIGHT: case 'd': return KB_HELD_RIGHT;
    case KB_KEY_UP: return KB_HELD_UP;
    case KB_KEY_DOWN: return KB_HELD_DOWN;
    default: return -1;
    }
}

static void release_held(kb_session *s)
{
    for (int i = 0; i < KB_HELD_COUNT; ++i) s->held[i].down = false;
}

/* Smooth motion for held keys: aim in rad/s, power in units/s, cue-ball
 * placement in m/s, each easing up from a slow start. */
static void update_held(kb_session *s, double dt)
{
    kb_play *p = &s->play;
    bool any = false;
    for (int i = 0; i < KB_HELD_COUNT; ++i) {
        if (s->held[i].down && s->time - s->held[i].last > HOLD_LOST) s->held[i].down = false;
        any |= s->held[i].down;
    }
    if (!any || !s->releases_seen) return;
    if (kb_ses_top(s) != KB_SCREEN_GAME || !p->active || p->replaying ||
        (p->phase != KB_TURN_AIM && p->phase != KB_TURN_PLACE)) {
        release_held(s);
        return;
    }
    for (int i = 0; i < KB_HELD_COUNT; ++i) {
        if (!s->held[i].down) continue;
        double t = s->time - s->held[i].since - HOLD_DELAY;
        if (t <= 0) continue;
        double ramp = fmin(1.0, t / HOLD_RAMP), e = ramp * ramp;
        bool fine = s->held[i].fine;
        if (p->phase == KB_TURN_PLACE) {
            double speed = (fine ? 0.05 : 0.18 + 0.9 * e) * dt;
            double fx = s->cam.target[0] - s->cam.eye[0], fy = s->cam.target[1] - s->cam.eye[1];
            if (s->cam.overhead) {
                fx = s->cam.up[0];
                fy = s->cam.up[1];
            }
            double fl = sqrt(fx * fx + fy * fy);
            if (fl < 1e-6) {
                fx = 0;
                fy = 1;
            } else {
                fx /= fl;
                fy /= fl;
            }
            double dx = 0, dy = 0;
            if (i == KB_HELD_UP) { dx = fx; dy = fy; }
            else if (i == KB_HELD_DOWN) { dx = -fx; dy = -fy; }
            else if (i == KB_HELD_LEFT) { dx = -fy; dy = fx; }
            else { dx = fy; dy = -fx; }
            double x = p->place_x + dx * speed, y = p->place_y + dy * speed;
            if (kb_pool_cue_placement_valid(&p->world, p->place_kitchen, x, y)) {
                p->place_x = x;
                p->place_y = y;
                kb_physics_ball_set(&p->world, 0, (kb_vec3){x, y, 0});
            }
            continue;
        }
        if (i == KB_HELD_LEFT || i == KB_HELD_RIGHT) {
            double rate = fine ? 0.035 : 0.10 + 1.5 * e;
            p->aim = wrap_angle(p->aim + (i == KB_HELD_LEFT ? rate : -rate) * dt);
        } else {
            double rate = 0.22 + 0.9 * e;
            set_power(s, p->power + (i == KB_HELD_UP ? rate : -rate) * dt);
        }
    }
}

static double hold_step(kb_play *p, uint32_t key, bool repeat, double now)
{
    if (!repeat || p->hold_key != key || now - p->hold_last > 0.25) p->hold_t = 0;
    else p->hold_t += now - p->hold_last;
    p->hold_key = key;
    p->hold_last = now;
    return 1.0 + fmin(p->hold_t * 6.0, 14.0);
}

static void cycle_pocket(kb_play *p, int dir)
{
    p->called_pocket = p->called_pocket < 0 ? 0 : (p->called_pocket + dir + 6) % 6;
    p->call_manual = true;
}

static void place_cue(kb_session *s, double x, double y)
{
    kb_play *p = &s->play;
    if (kb_pool_cue_placement_valid(&p->world, p->place_kitchen, x, y)) {
        p->place_x = x;
        p->place_y = y;
        kb_physics_ball_set(&p->world, 0, (kb_vec3){x, y, 0});
    }
}

static void confirm_place(kb_session *s)
{
    kb_play *p = &s->play;
    if (!kb_pool_cue_placement_valid(&p->world, p->place_kitchen, p->place_x, p->place_y)) return;
    if (p->state.phase == KB_POOL_BALL_IN_HAND) p->state.phase = KB_POOL_AIM;
    p->phase = KB_TURN_AIM;
    aim_at_nearest(p);
    cue(s, KB_AUDIO_CUE_UI_CONFIRM, 850);
}

static void practice_new_rack(kb_session *s)
{
    start_play(s, KB_GAME_PRACTICE, false, KB_AI_AMATEUR, -1, false);
    banner(s, "New rack", "", kb_rgb(236, 232, 222), 1.0);
}

static void game_key(kb_session *s, const kb_input *in)
{
    kb_play *p = &s->play;
    uint32_t key = in->key;
    bool fine = in->shift;
    double now = s->time;
    if (key == KB_KEY_ESCAPE || key == 'p') {
        if (p->replaying) {
            p->replaying = false;
            return;
        }
        push(s, KB_SCREEN_PAUSE);
        cue(s, KB_AUDIO_CUE_UI_CONFIRM, 800);
        return;
    }
    if (key == 'h' || key == KB_KEY_F1) {
        push(s, KB_SCREEN_HELP);
        return;
    }
    if (key == KB_KEY_TAB || key == 'o') {
        s->cam.overhead = !s->cam.overhead;
        return;
    }
    if (key == 'g') {
        s->prefs.aim_assist = (uint8_t)((s->prefs.aim_assist + 1) % KB_ASSIST_PREF_COUNT);
        save_prefs(s);
        static const char *names[] = {"Aim assist: auto", "Aim assist: off", "Aim assist: basic", "Aim assist: full"};
        banner(s, "", names[s->prefs.aim_assist], kb_rgb(236, 232, 222), 1.2);
        return;
    }
    if (key == 'c' || key == 'v') {
        s->cam.yaw_offset = wrap_angle(s->cam.yaw_offset + (key == 'c' ? -0.12 : 0.12));
        return;
    }
    if (key == 'w' || key == 's') {
        s->cam.pitch = clampd(s->cam.pitch + (key == 'w' ? 0.07 : -0.07), 0.08, 1.35);
        return;
    }
    if (key == '-' || key == '=' || key == '+') {
        s->cam.zoom = clampd(s->cam.zoom * (key == '-' ? 1.12 : 1 / 1.12), 0.45, 2.6);
        return;
    }
    if (key == 'r' && p->have_replay && !p->replaying &&
        (p->phase == KB_TURN_AIM || p->phase == KB_TURN_PLACE || p->phase == KB_TURN_THINK)) {
        start_replay(s);
        return;
    }
    if (p->replaying) {
        if (key == KB_KEY_ENTER || key == KB_KEY_SPACE) p->replaying = false;
        return;
    }
    if (p->phase == KB_TURN_MOVING) {
        /* first press fast-forwards, a second one skips to where the balls stop */
        if ((key == KB_KEY_SPACE || key == KB_KEY_ENTER) && !in->repeat) {
            if (p->fast) p->skip = true;
            p->fast = true;
        }
        return;
    }
    if ((p->phase == KB_TURN_THINK || p->phase == KB_TURN_CPU_PLACE || p->phase == KB_TURN_CPU_AIM) &&
        (key == KB_KEY_SPACE || key == KB_KEY_ENTER)) {
        p->hurry = true;
        return;
    }
    if (p->type == KB_GAME_PRACTICE && p->challenge < 0) {
        if (key == 'n') {
            practice_new_rack(s);
            return;
        }
        if (key == KB_KEY_BACKSPACE && p->can_undo && (p->phase == KB_TURN_AIM || p->phase == KB_TURN_PLACE)) {
            p->world = p->undo_world;
            p->state = p->undo_state;
            p->can_undo = false;
            begin_turn(s);
            banner(s, "", "Shot undone.", kb_rgb(236, 232, 222), 1.0);
            return;
        }
        if (key == 'm' && p->phase == KB_TURN_AIM) {
            p->place_kitchen = false;
            p->place_x = p->world.balls[0].position.x;
            p->place_y = p->world.balls[0].position.y;
            p->phase = KB_TURN_PLACE;
            return;
        }
    }
    if (p->challenge >= 0 && key == 'n') {
        p->challenge_attempts = 0;
        reset_challenge_attempt(s);
        return;
    }
    int hc = held_class(key);
    bool smooth = s->releases_seen && hc >= 0 && (p->phase == KB_TURN_PLACE || p->phase == KB_TURN_AIM);
    if (smooth) {
        /* the hold is driven from update_held(); repeats only keep it alive */
        if (!in->repeat || !s->held[hc].down) {
            s->held[hc].down = true;
            s->held[hc].fine = fine;
            s->held[hc].since = now;
        }
        s->held[hc].last = now;
        if (in->repeat) return;
    }
    if (p->phase == KB_TURN_PLACE) {
        double step = 0.006 * (smooth ? 1.0 : hold_step(p, key, in->repeat, now)) * (fine ? 0.25 : 1.0);
        double x = p->place_x, y = p->place_y;
        /* Arrow keys move the ball relative to the screen. */
        double fx = s->cam.target[0] - s->cam.eye[0], fy = s->cam.target[1] - s->cam.eye[1];
        if (s->cam.overhead) {
            fx = s->cam.up[0];
            fy = s->cam.up[1];
        }
        double fl = sqrt(fx * fx + fy * fy);
        if (fl < 1e-6) {
            fx = 0;
            fy = 1;
        } else {
            fx /= fl;
            fy /= fl;
        }
        double rx = fy, ry = -fx;
        if (key == KB_KEY_UP) { x += fx * step; y += fy * step; }
        else if (key == KB_KEY_DOWN) { x -= fx * step; y -= fy * step; }
        else if (key == KB_KEY_LEFT || key == 'a') { x -= rx * step; y -= ry * step; }
        else if (key == KB_KEY_RIGHT || key == 'd') { x += rx * step; y += ry * step; }
        else if (key == KB_KEY_ENTER || key == KB_KEY_SPACE) { confirm_place(s); return; }
        place_cue(s, x, y);
        return;
    }
    if (p->phase == KB_TURN_AIM && p->state.phase == KB_POOL_BREAK && key == 'm') {
        p->place_kitchen = true;
        p->place_x = p->world.balls[0].position.x;
        p->place_y = p->world.balls[0].position.y;
        p->phase = KB_TURN_PLACE;
        return;
    }
    if (p->phase != KB_TURN_AIM) return;
    switch (key) {
    case KB_KEY_LEFT:
    case 'a':
    case KB_KEY_RIGHT:
    case 'd': {
        double base = fine ? 0.0006 : 0.0045;
        double step = base * (smooth ? 1.0 : hold_step(p, key, in->repeat, now));
        p->aim = wrap_angle(p->aim + ((key == KB_KEY_LEFT || key == 'a') ? step : -step));
        break;
    }
    case 'f': {
        /* Fine nudge for terminals without modifier reporting. */
        p->aim = wrap_angle(p->aim + 0.0006);
        break;
    }
    case KB_KEY_UP: set_power(s, p->power + 0.0125 * (smooth ? 1.0 : hold_step(p, key, in->repeat, now))); break;
    case KB_KEY_DOWN: set_power(s, p->power - 0.0125 * (smooth ? 1.0 : hold_step(p, key, in->repeat, now))); break;
    case 'i': p->tip_y = clampd(p->tip_y + 0.15, -0.9, 0.9); break;
    case 'k': p->tip_y = clampd(p->tip_y - 0.15, -0.9, 0.9); break;
    case 'j': p->tip_x = clampd(p->tip_x - 0.15, -0.9, 0.9); break;
    case 'l': p->tip_x = clampd(p->tip_x + 0.15, -0.9, 0.9); break;
    case 'u': p->tip_x = p->tip_y = 0; break;
    case 'e': p->elevation = clampd(p->elevation + 0.1, 0, 1); break;
    case 'b': p->elevation = clampd(p->elevation - 0.1, 0, 1); break;
    case '[': cycle_pocket(p, -1); break;
    case ']': cycle_pocket(p, 1); break;
    case KB_KEY_SPACE:
    case KB_KEY_ENTER: human_fire(s); break;
    default: break;
    }
    double len = sqrt(p->tip_x * p->tip_x + p->tip_y * p->tip_y);
    if (len > 0.9) {
        p->tip_x *= 0.9 / len;
        p->tip_y *= 0.9 / len;
    }
}

static int hit_at(const kb_session *s, double x, double y)
{
    for (int i = s->hit_count - 1; i >= 0; --i) {
        const kb_hit_region *h = &s->hits[i];
        if (x >= h->x && y >= h->y && x < h->x + h->w && y < h->y + h->h) return h->id;
    }
    return KB_HIT_NONE;
}

static void pointer_power(kb_session *s)
{
    for (int i = 0; i < s->hit_count; ++i)
        if (s->hits[i].id == KB_HIT_POWER) {
            const kb_hit_region *h = &s->hits[i];
            if (h->w >= h->h) set_power(s, (s->px - h->x) / h->w);
            else set_power(s, 1.0 - (s->py - h->y) / h->h);
        }
}

static void pointer_spin(kb_session *s)
{
    for (int i = 0; i < s->hit_count; ++i)
        if (s->hits[i].id == KB_HIT_SPIN) {
            const kb_hit_region *h = &s->hits[i];
            double x = ((s->px - h->x) / h->w) * 2 - 1, y = -(((s->py - h->y) / h->h) * 2 - 1);
            double l = sqrt(x * x + y * y);
            if (l > 0.9) {
                x *= 0.9 / l;
                y *= 0.9 / l;
            }
            s->play.tip_x = x;
            s->play.tip_y = y;
        }
}

static void pointer_aim(kb_session *s)
{
    kb_play *p = &s->play;
    double t[2];
    if (!table_point(s, s->px, s->py, t)) return;
    if (p->phase == KB_TURN_AIM) {
        double dx = t[0] - p->world.balls[0].position.x, dy = t[1] - p->world.balls[0].position.y;
        if (dx * dx + dy * dy > 1e-6) p->aim = atan2(dy, dx);
    } else if (p->phase == KB_TURN_PLACE) {
        place_cue(s, t[0], t[1]);
    }
}

static void pointer_button(kb_session *s, const kb_input *in)
{
    kb_session_screen_id top = kb_ses_top(s);
    kb_play *p = &s->play;
    if (in->button == 3) {
        s->right_down = in->pressed;
        s->drag_x = in->x;
        s->drag_y = in->y;
        return;
    }
    if (in->button != 1) return;
    if (!in->pressed) {
        s->left_down = false;
        if (s->left_target == KB_HIT_NONE && top == KB_SCREEN_GAME && p->phase == KB_TURN_PLACE) confirm_place(s);
        s->left_target = KB_HIT_NONE;
        return;
    }
    s->left_down = true;
    int id = hit_at(s, in->x, in->y);
    s->left_target = id;
    if (top == KB_SCREEN_ATTRACT) {
        leave_to_title(s);
        return;
    }
    if (id >= KB_HIT_MENU && id < KB_HIT_MENU + 100) {
        int item = id - KB_HIT_MENU;
        if (top == KB_SCREEN_SETTINGS) {
            s->sel[top] = item;
            if (item == SET_BACK) back(s);
            else adjust_setting(s, item, 1);
        } else if (top == KB_SCREEN_CHALLENGES) {
            s->sel[top] = item;
            kb_input enter = {.kind = KB_INPUT_KEY, .key = KB_KEY_ENTER, .pressed = true};
            menu_key(s, enter.key);
        } else if (top == KB_SCREEN_SETUP && item < 3) {
            s->sel[top] = item;
            setup_adjust(s, 1);
        } else {
            s->sel[top] = item;
            activate_menu(s, top, item);
        }
        return;
    }
    switch (id) {
    case KB_HIT_BACK: back(s); return;
    case KB_HIT_HELP_PREV: s->help_page = (s->help_page + kb_ui_help_pages() - 1) % kb_ui_help_pages(); return;
    case KB_HIT_HELP_NEXT: s->help_page = (s->help_page + 1) % kb_ui_help_pages(); return;
    case KB_HIT_PAUSE: push(s, KB_SCREEN_PAUSE); return;
    case KB_HIT_SHOOT:
        if (top == KB_SCREEN_GAME && p->phase == KB_TURN_AIM && kb_ses_human_turn(s)) human_fire(s);
        else if (top == KB_SCREEN_GAME && p->phase == KB_TURN_PLACE) confirm_place(s);
        return;
    case KB_HIT_POWER:
        if (kb_ses_human_turn(s) && p->phase == KB_TURN_AIM) pointer_power(s);
        return;
    case KB_HIT_SPIN:
        if (kb_ses_human_turn(s) && p->phase == KB_TURN_AIM) pointer_spin(s);
        return;
    default: break;
    }
    if (top == KB_SCREEN_GAME && kb_ses_human_turn(s)) pointer_aim(s);
}

void kb_session_input(kb_session *s, const kb_input *in)
{
    if (!s || !in) return;
    kb_session_screen_id top = kb_ses_top(s);
    if (in->kind != KB_INPUT_POINTER_MOVE || s->left_down || s->right_down) s->idle = 0;
    switch (in->kind) {
    case KB_INPUT_FOCUS:
        if (!in->focused) {
            release_held(s);
            s->left_down = s->right_down = false;
            if (top == KB_SCREEN_GAME && s->play.active && !s->play.attract && s->play.phase != KB_TURN_MOVING)
                push(s, KB_SCREEN_PAUSE);
        }
        return;
    case KB_INPUT_POINTER_LEAVE:
        s->pointer_visible = false;
        s->left_down = s->right_down = false;
        return;
    case KB_INPUT_POINTER_MOVE: {
        double dx = in->x - s->px, dy = in->y - s->py;
        s->px = in->x;
        s->py = in->y;
        s->pointer_visible = true;
        int id = hit_at(s, in->x, in->y);
        s->hover = id >= KB_HIT_MENU && id < KB_HIT_MENU + 100 ? id - KB_HIT_MENU : -1;
        if (s->hover >= 0 && top != KB_SCREEN_GAME && top != KB_SCREEN_ATTRACT && s->sel[top] != s->hover) {
            s->sel[top] = s->hover;
            if (top == KB_SCREEN_CHALLENGES && s->hover < (int)kb_challenge_count()) s->challenge_sel = s->hover;
        }
        if (s->right_down && top == KB_SCREEN_GAME) {
            s->cam.yaw_offset = wrap_angle(s->cam.yaw_offset - dx * 0.006);
            s->cam.pitch = clampd(s->cam.pitch + dy * 0.004, 0.08, 1.35);
        }
        if (s->left_down && top == KB_SCREEN_GAME && kb_ses_human_turn(s)) {
            if (s->left_target == KB_HIT_POWER) pointer_power(s);
            else if (s->left_target == KB_HIT_SPIN) pointer_spin(s);
            else if (s->left_target == KB_HIT_NONE) pointer_aim(s);
        }
        return;
    }
    case KB_INPUT_POINTER_BUTTON:
        s->px = in->x;
        s->py = in->y;
        pointer_button(s, in);
        return;
    case KB_INPUT_POINTER_WHEEL:
        if (top == KB_SCREEN_GAME) s->cam.zoom = clampd(s->cam.zoom * (in->wheel > 0 ? 1 / 1.1 : 1.1), 0.45, 2.6);
        else if (in->wheel != 0) menu_move(s, top, in->wheel > 0 ? -1 : 1);
        return;
    case KB_INPUT_KEY: break;
    }
    if (!in->pressed) {
        int hc = held_class(in->key);
        s->releases_seen = true;
        if (hc >= 0) s->held[hc].down = false;
        return;
    }
    if (in->repeat && (in->key == KB_KEY_ESCAPE || in->key == 'p')) return;
    if (top == KB_SCREEN_ATTRACT) {
        leave_to_title(s);
        return;
    }
    if (top == KB_SCREEN_GAME) {
        game_key(s, in);
        return;
    }
    menu_key(s, in->key);
}

bool kb_session_action_input(kb_action action, bool pressed, bool repeat, kb_input *out)
{
    uint32_t key = 0;
    switch (action) {
    case KB_ACTION_AIM_LEFT: key = KB_KEY_LEFT; break;
    case KB_ACTION_AIM_RIGHT: key = KB_KEY_RIGHT; break;
    case KB_ACTION_AIM_FINE: key = 'f'; break;
    case KB_ACTION_POWER: key = KB_KEY_SPACE; break;
    case KB_ACTION_POWER_UP: key = KB_KEY_UP; break;
    case KB_ACTION_POWER_DOWN: key = KB_KEY_DOWN; break;
    case KB_ACTION_SPIN_MODE: key = 'u'; break;
    case KB_ACTION_SPIN_LEFT: key = 'j'; break;
    case KB_ACTION_SPIN_RIGHT: key = 'l'; break;
    case KB_ACTION_SPIN_UP: key = 'i'; break;
    case KB_ACTION_SPIN_DOWN: key = 'k'; break;
    case KB_ACTION_ELEVATION_UP: key = 'e'; break;
    case KB_ACTION_ELEVATION_DOWN: key = 'b'; break;
    case KB_ACTION_CAMERA_LEFT: key = 'c'; break;
    case KB_ACTION_CAMERA_RIGHT: key = 'v'; break;
    case KB_ACTION_CAMERA_UP: key = 'w'; break;
    case KB_ACTION_CAMERA_DOWN: key = 's'; break;
    case KB_ACTION_OVERHEAD: key = KB_KEY_TAB; break;
    case KB_ACTION_CONFIRM: key = KB_KEY_ENTER; break;
    case KB_ACTION_CANCEL: key = KB_KEY_ESCAPE; break;
    case KB_ACTION_POCKET_PREVIOUS: key = '['; break;
    case KB_ACTION_POCKET_NEXT: key = ']'; break;
    case KB_ACTION_PAUSE: key = 'p'; break;
    case KB_ACTION_HELP: key = 'h'; break;
    case KB_ACTION_SETTINGS: key = 'p'; break;
    case KB_ACTION_AIM_GUIDE: key = 'g'; break;
    case KB_ACTION_REDUCED_MOTION: key = 0; break;
    case KB_ACTION_RERACK: key = 'n'; break;
    case KB_ACTION_QUIT: key = KB_KEY_ESCAPE; break;
    case KB_ACTION_COUNT: break;
    }
    if (!key || !out) return false;
    memset(out, 0, sizeof *out);
    out->kind = KB_INPUT_KEY;
    out->key = key;
    out->pressed = pressed;
    out->repeat = repeat;
    return true;
}

/* --- update ------------------------------------------------------------ */

static void tick_banners(kb_session *s, double dt)
{
    s->banner_t += dt;
    int keep = 0;
    for (int i = 0; i < s->flash_count; ++i) {
        s->flashes[i].t += (float)(dt / 0.9);
        if (s->flashes[i].t < 1.0f) s->flashes[keep++] = s->flashes[i];
    }
    s->flash_count = keep;
}

/* Rolling on the cloth, from whichever world is on screen; eased so the
 * loop never clicks when it starts or stops. */
static void update_roll(kb_session *s, double dt)
{
    const kb_play *p = &s->play;
    kb_session_screen_id top = kb_ses_top(s);
    double want = 0;
    bool shown = p->active && (top == KB_SCREEN_GAME || top == KB_SCREEN_ATTRACT || top == KB_SCREEN_GAME_OVER);
    if (shown && p->replaying) want = kb_audio_runtime_roll_level(&p->replay_world);
    else if (shown && p->phase == KB_TURN_MOVING && !p->skip) want = kb_audio_runtime_roll_level(&p->world);
    if (p->attract) want *= 0.6;
    double k = dt / (dt + (want > s->roll_level ? 0.03 : 0.12));
    s->roll_level += (want - s->roll_level) * k;
    if (s->roll_level < 1e-3) s->roll_level = 0;
    if (s->roll_voice >= 0 || s->roll_level > 0)
        (void)kb_audio_runtime_roll(&s->audio, s->audio_ready, &s->roll_voice, s->roll_level);
}

static void update_audio(kb_session *s, double dt)
{
    if (s->audio_ready) kilix_game_audio_update(&s->audio, (float)dt);
    update_roll(s, dt);
    kb_audio_runtime_flush(&s->audio, s->audio_ready, &s->aframe);
    kb_audio_runtime_diagnostics next = kb_audio_runtime_get_diagnostics();
    if (s->audio_ready && !s->adiag_reported &&
        kb_notice_audio_diagnostics_changed(s->adiag.overflow, s->adiag.playback_failed, s->adiag.loop_failed,
                                            next.overflow, next.playback_failed, next.loop_failed)) {
        (void)kb_notice_post(&s->notice, KB_NOTICE_AUDIO_DEGRADED, 8000, false);
        s->adiag_reported = true;
    }
    s->adiag = next;
}

bool kb_session_update(kb_session *s, double dt)
{
    if (!s) return false;
    if (!(dt >= 0) || dt > 0.25) dt = 0.25;
    s->time += dt;
    s->idle += dt;
    s->orbit += dt * 0.06;
    kb_session_screen_id top = kb_ses_top(s);
    if (top == KB_SCREEN_TITLE && s->idle > ATTRACT_IDLE) {
        start_play(s, KB_GAME_EIGHT_BALL, true, KB_AI_PRO, -1, true);
        push(s, KB_SCREEN_ATTRACT);
        set_music(s, KB_AUDIO_MUSIC_TITLE);
        top = KB_SCREEN_ATTRACT;
    }
    bool paused = top == KB_SCREEN_PAUSE || top == KB_SCREEN_SETTINGS || top == KB_SCREEN_HELP;
    bool replay_only = top == KB_SCREEN_GAME_OVER;
    update_held(s, dt);
    if (s->play.active && !paused && (!replay_only || s->play.replaying)) update_play(s, dt);
    update_camera(s, dt);
    tick_banners(s, dt);
    double ms = dt * 1000.0;
    kb_notice_tick(&s->notice, ms > 4e9 ? UINT32_MAX : (uint32_t)(ms + 0.5));
    update_audio(s, dt);
    return true;
}

/* --- frame ------------------------------------------------------------- */

static void add_aim_decals(kb_session *s, kb_scene_view *v)
{
    kb_play *p = &s->play;
    const kb_physics_world *w = &p->world;
    bool human = kb_ses_human_turn(s);
    if (p->phase != KB_TURN_AIM || !human) return;
    int assist = kb_ses_effective_assist(s);
    kb_aim_prediction pr;
    if (!kb_aim_predict(w, p->aim, p->tip_y, &pr)) return;
    float r = (float)w->profile.ball_radius;
    if (assist == KB_AIM_ASSIST_OFF) {
        double len = 0.3;
        kb_scene_add_line(v, (float)(pr.start[0] + pr.dir[0] * r), (float)(pr.start[1] + pr.dir[1] * r),
                          (float)(pr.start[0] + pr.dir[0] * len), (float)(pr.start[1] + pr.dir[1] * len), 0.003f,
                          KB_SCENE_WHITE_SOFT, false);
        return;
    }
    kb_scene_add_line(v, (float)(pr.start[0] + pr.dir[0] * r), (float)(pr.start[1] + pr.dir[1] * r),
                      (float)pr.contact[0], (float)pr.contact[1], 0.0032f, KB_SCENE_WHITE, true);
    bool on_eight = kb_pool_on_eight(&p->state, w);
    if (pr.hits_ball) {
        v->ghost_ball = true;
        v->ghost_x = pr.contact[0];
        v->ghost_y = pr.contact[1];
        uint16_t legal = kb_pool_legal_targets(&p->state, w);
        bool ok = (legal & (1u << pr.ball)) != 0;
        kb_scene_color oc = ok ? KB_SCENE_GOLD : KB_SCENE_RED;
        double olen = assist == KB_AIM_ASSIST_FULL ? 1.0 : 0.28;
        double ex = pr.object_start[0] + (pr.object_end[0] - pr.object_start[0]) * olen;
        double ey = pr.object_start[1] + (pr.object_end[1] - pr.object_start[1]) * olen;
        if (assist == KB_AIM_ASSIST_BASIC) {
            double dx = pr.object_end[0] - pr.object_start[0], dy = pr.object_end[1] - pr.object_start[1];
            double l = sqrt(dx * dx + dy * dy);
            double cap = 0.22;
            if (l > cap) {
                ex = pr.object_start[0] + dx / l * cap;
                ey = pr.object_start[1] + dy / l * cap;
            }
        }
        kb_scene_add_line(v, (float)pr.object_start[0], (float)pr.object_start[1], (float)ex, (float)ey, 0.004f, oc,
                          false);
        if (assist == KB_AIM_ASSIST_FULL) {
            kb_scene_add_line(v, (float)pr.contact[0], (float)pr.contact[1], (float)pr.cue_end[0],
                              (float)pr.cue_end[1], 0.0026f, KB_SCENE_CYAN, true);
            if (pr.object_pocket >= 0 && ok && !on_eight) v->highlight_pocket = pr.object_pocket;
        }
        if (on_eight && pr.ball == 8 && !p->call_manual && pr.object_pocket >= 0) p->called_pocket = pr.object_pocket;
    } else if (assist == KB_AIM_ASSIST_FULL && pr.hits_cushion) {
        kb_scene_add_ring(v, (float)pr.contact[0], (float)pr.contact[1], r, r * 0.16f, KB_SCENE_WHITE_SOFT);
        kb_scene_add_line(v, (float)pr.contact[0], (float)pr.contact[1], (float)pr.bounce_end[0],
                          (float)pr.bounce_end[1], 0.0026f, KB_SCENE_WHITE_SOFT, true);
    }
    if (on_eight) v->highlight_pocket = p->called_pocket;
}

void kb_session_frame(kb_session *s, unsigned width, unsigned height, kb_scene_view *v, kb_canvas *overlay)
{
    if (!s || !v) return;
    s->width = width;
    s->height = height;
    kb_play *p = &s->play;
    const kb_physics_world *world = p->active ? (p->replaying ? &p->replay_world : &p->world) : NULL;
    static kb_physics_world empty;
    static bool empty_ready;
    if (!world) {
        if (!empty_ready) {
            kb_physics_profile profile = s->content.physics;
            kb_physics_world_init(&empty, &profile);
            kb_pool_rack(&empty, KB_GAME_EIGHT_BALL, 7);
            empty_ready = true;
        }
        world = &empty;
    }
    *v = kb_scene_view_default(world);
    for (int i = 0; i < 3; ++i) {
        v->eye[i] = s->cam.eye[i];
        v->target[i] = s->cam.target[i];
        v->up[i] = s->cam.up[i];
    }
    if (!s->cam.init) {
        update_camera(s, 0);
        for (int i = 0; i < 3; ++i) {
            v->eye[i] = s->cam.eye[i];
            v->target[i] = s->cam.target[i];
            v->up[i] = s->cam.up[i];
        }
    }
    v->fov_y = s->cam.fov > 0.1f ? s->cam.fov : 0.78f;
    v->cloth_rgb = kb_session_cloth_rgb(s);
    v->time = (float)s->time;
    v->flash_count = s->flash_count;
    memcpy(v->flashes, s->flashes, sizeof v->flashes);
    kb_session_screen_id top = kb_ses_top(s);
    v->skip_world = (top == KB_SCREEN_TITLE || top == KB_SCREEN_SETUP || top == KB_SCREEN_CHALLENGES ||
                     top == KB_SCREEN_STATS || ((top == KB_SCREEN_SETTINGS || top == KB_SCREEN_HELP) && !p->active)) &&
                    s->title_loaded;
    if (p->active && !p->replaying) {
        bool show_cue = p->phase == KB_TURN_AIM || p->phase == KB_TURN_STROKE || p->phase == KB_TURN_CPU_AIM ||
                        p->phase == KB_TURN_THINK;
        v->show_cue = show_cue;
        v->cue_angle = p->aim;
        v->cue_elevation = 0.06 + p->elevation * 0.5;
        v->cue_tip_x = p->tip_x;
        v->cue_tip_y = p->tip_y;
        double pull = 0.02 + p->power * 0.06;
        if (p->phase == KB_TURN_STROKE) {
            double t = p->phase_t;
            double back_amt = 0.03 + p->strike.power * 0.14;
            if (t < 0.4) pull = 0.02 + back_amt * (t / 0.4);
            else pull = 0.02 + back_amt * (1.0 - clampd((t - 0.4) / 0.15, 0, 1));
            pull = fmax(pull - 0.02 * clampd((t - 0.45) / 0.1, 0, 1), 0.0);
        } else if (p->phase == KB_TURN_THINK) {
            pull = 0.12;
        }
        v->cue_pull = pull;
        add_aim_decals(s, v);
        if (p->phase == KB_TURN_PLACE || p->phase == KB_TURN_CPU_PLACE) {
            v->placement = true;
            v->placement_valid = kb_pool_cue_placement_valid(&p->world, p->place_kitchen, p->world.balls[0].position.x,
                                                             p->world.balls[0].position.y);
            if (p->place_kitchen) {
                float hy = (float)kb_pool_head_string_y(&p->world);
                float hw = (float)p->world.profile.table_half_width;
                kb_scene_add_line(v, -hw, hy, hw, hy, 0.003f, KB_SCENE_WHITE_SOFT, true);
            }
        }
        if (p->phase == KB_TURN_CPU_AIM && p->called_pocket >= 0) v->highlight_pocket = p->called_pocket;
    }
    if (overlay) {
        kb_canvas_clear(overlay, 0);
        s->hit_count = 0;
        kb_ui_draw(s, overlay);
    }
}

/* --- lifecycle --------------------------------------------------------- */

void kb_session_options_default(kb_session_options *o)
{
    memset(o, 0, sizeof *o);
    o->launch = KB_LAUNCH_TITLE;
    o->opponent = -1;
    o->difficulty = -1;
    o->persist = true;
    o->audio = true;
    o->seed = 0x6b62u;
}

static bool load_art(const char *name, kb_image *img)
{
    char rel[96], path[4096];
    (void)snprintf(rel, sizeof rel, "assets/graphics/%s", name);
    return kb_data_path(rel, path, sizeof path) && kb_image_load_png(path, img);
}

static void init_audio(kb_session *s)
{
    kilix_game_audio_options ao;
    char err[128] = {0}, root[4096] = {0};
    kilix_game_audio_options_init(&ao);
    ao.mixer = kb_audio_runtime_mixer_options();
    ao.cue_count = KB_AUDIO_CUE_COUNT;
    if (kb_data_root(root, sizeof root)) ao.data.local_root = root;
    ao.data.environment_variable = "KILIX_BILLIARDS_DATA_DIR";
    ao.cues = kb_audio_runtime_cues;
    ao.cue_spec_count = kb_audio_runtime_cue_count;
    ao.scenes = kb_audio_runtime_scenes;
    ao.scene_count = kb_audio_runtime_scene_count;
    ao.require_mixer = false;
    s->audio_ready = kilix_game_audio_init(&s->audio, &ao, err, sizeof err);
    if (s->audio_ready && !kilix_game_audio_is_running(&s->audio)) {
        /* no sound sink: play silently instead of failing every cue */
        kilix_game_audio_shutdown(&s->audio);
        s->audio_ready = false;
    }
    if (!s->audio_ready) {
        (void)kb_notice_post(&s->notice, KB_NOTICE_AUDIO_UNAVAILABLE, 8000, false);
        return;
    }
    if (!kb_audio_runtime_bank_complete(&s->audio)) {
        /* some cue files are missing or unreadable: say so once, up front */
        (void)kb_notice_post(&s->notice, KB_NOTICE_AUDIO_DEGRADED, 8000, false);
        s->adiag_reported = true;
    }
    apply_audio(s);
    s->adiag = kb_audio_runtime_get_diagnostics();
    kb_audio_runtime_start_beds(&s->audio, s->audio_ready);
}

kb_session *kb_session_create(const kb_session_options *opt)
{
    kb_session *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    kb_session_options_default(&s->opt);
    if (opt) s->opt = *opt;
    if (s->opt.content) s->content = *s->opt.content;
    else s->content.physics = kb_physics_default_profile();
    s->opt.content = NULL;
    s->rng = s->opt.seed ^ UINT64_C(0x1234abcd5678ef90);
    s->hover = -1;
    s->play.challenge = -1;
    kb_prefs_default(&s->prefs);
    kb_stats_default(&s->stats);
    kb_audio_frame_reset(&s->aframe);
    s->roll_voice = -1;
    s->power_step = -1;
    if (s->opt.initial_notice != KB_NOTICE_NONE) (void)kb_notice_post(&s->notice, s->opt.initial_notice, 8000, false);
    if (s->opt.persist) {
        bool missing = false;
        kb_storage_open(&s->storage, s->opt.storage_dir);
        s->storage_open = true;
        if (!kb_storage_load_prefs(&s->storage, &s->prefs, &missing)) {
            kb_prefs_default(&s->prefs);
            s->prefs_blocked = true;
            (void)kb_notice_post(&s->notice, KB_NOTICE_SAVE_INCOMPATIBLE, 8000, false);
        }
        if (!kb_storage_load_stats(&s->storage, &s->stats, &missing)) {
            kb_stats_default(&s->stats);
            s->stats_blocked = true;
        }
        if (kb_storage_load_game(&s->storage, &s->content, &s->save, &missing)) s->have_save = !missing;
        else (void)kb_notice_post(&s->notice, KB_NOTICE_SAVE_INCOMPATIBLE, 8000, false);
        if (!s->storage.prefs_ok || !s->storage.game_ok) (void)kb_notice_post(&s->notice, KB_NOTICE_SAVE_FAILED, 8000, false);
    }
    s->cam.pitch = 0.30;
    s->cam.zoom = 1.0;
    s->cam.fov = 0.78f;
    s->cam.overhead = s->prefs.overhead_camera;
    s->title_loaded = load_art("title.png", &s->title_art);
    s->emblem_loaded = load_art("emblem.png", &s->emblem);
    if (s->opt.audio) init_audio(s);
    s->music = 0;
    kb_ai_level level = (kb_ai_level)(s->opt.difficulty >= 0 && s->opt.difficulty < KB_AI_LEVEL_COUNT
                                          ? s->opt.difficulty
                                          : s->prefs.difficulty);
    bool cpu = s->opt.opponent >= 0 ? s->opt.opponent == 0 : s->prefs.opponent == KB_OPPONENT_CPU;
    switch (s->opt.launch) {
    case KB_LAUNCH_MATCH:
        if (s->have_save) resume_saved(s);
        else start_play(s, KB_GAME_EIGHT_BALL, cpu, level, -1, false);
        reset_to(s, KB_SCREEN_GAME);
        break;
    case KB_LAUNCH_PRACTICE:
        start_play(s, KB_GAME_PRACTICE, false, level, -1, false);
        reset_to(s, KB_SCREEN_GAME);
        break;
    case KB_LAUNCH_NEW_GAME:
        clear_saved_game(s);
        start_play(s, s->opt.game < KB_GAME_TYPE_COUNT ? s->opt.game : KB_GAME_EIGHT_BALL, cpu, level, -1, false);
        reset_to(s, KB_SCREEN_GAME);
        break;
    case KB_LAUNCH_TITLE:
    default:
        reset_to(s, KB_SCREEN_TITLE);
        set_music(s, KB_AUDIO_MUSIC_TITLE);
        break;
    }
    return s;
}

void kb_session_save(kb_session *s)
{
    if (!s) return;
    kb_play *p = &s->play;
    if (saveable(s) && p->phase != KB_TURN_MOVING && p->phase != KB_TURN_STROKE) save_game(s);
    save_prefs(s);
    save_stats(s);
}

void kb_session_destroy(kb_session *s)
{
    if (!s) return;
    kb_session_save(s);
    free_ai(&s->play);
    if (s->audio_ready) kilix_game_audio_shutdown(&s->audio);
    if (s->storage_open) kb_storage_close(&s->storage);
    kb_image_free(&s->title_art);
    kb_image_free(&s->emblem);
    kb_canvas_free(&s->title_scaled);
    free(s);
}

bool kb_session_quit_requested(const kb_session *s) { return !s || s->quit; }

bool kb_session_animating(const kb_session *s)
{
    return s && (s->play.active || !s->title_loaded);
}

kb_session_screen_id kb_session_screen(const kb_session *s) { return kb_ses_top(s); }
const kb_pool_state *kb_session_pool(const kb_session *s) { return &s->play.state; }
const kb_physics_world *kb_session_world(const kb_session *s) { return &s->play.world; }

bool kb_session_busy(const kb_session *s)
{
    const kb_play *p = &s->play;
    return p->active && (p->phase == KB_TURN_MOVING || p->phase == KB_TURN_THINK || p->phase == KB_TURN_STROKE ||
                         p->phase == KB_TURN_CPU_AIM || p->phase == KB_TURN_CPU_PLACE || p->phase == KB_TURN_SETTLE ||
                         p->replaying);
}

const kb_game_record *kb_session_game_record(const kb_session *s)
{
    return s && s->play.active && s->play.recording && s->record.count > 0 ? &s->record : NULL;
}
