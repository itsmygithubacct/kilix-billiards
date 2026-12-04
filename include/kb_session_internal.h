#ifndef KB_SESSION_INTERNAL_H
#define KB_SESSION_INTERNAL_H

/* Private session state shared by the game logic (session.c) and the
 * overlay drawing (session_ui.c). */

#include "kb_ai.h"
#include "kb_aim.h"
#include "kb_audio.h"
#include "kb_audio_runtime.h"
#include "kb_challenge.h"
#include "kb_game_record.h"
#include "kb_session.h"
#include "kb_store.h"
#include "kilix_game_audio.h"

#define KB_MAX_HITS 64
#define KB_STACK_DEPTH 8

typedef enum kb_turn_phase {
    KB_TURN_IDLE = 0,
    KB_TURN_AIM,        /* human aiming */
    KB_TURN_PLACE,      /* human placing the cue ball */
    KB_TURN_THINK,      /* CPU planning */
    KB_TURN_CPU_PLACE,  /* CPU moving the cue ball */
    KB_TURN_CPU_AIM,    /* CPU lining up */
    KB_TURN_STROKE,     /* cue animation */
    KB_TURN_MOVING,     /* balls rolling */
    KB_TURN_SETTLE,     /* short pause to read the outcome */
    KB_TURN_OVER
} kb_turn_phase;

typedef enum kb_hit_id {
    KB_HIT_NONE = 0,
    KB_HIT_MENU = 100,      /* + item index */
    KB_HIT_SHOOT = 300,
    KB_HIT_POWER,
    KB_HIT_SPIN,
    KB_HIT_PAUSE,
    KB_HIT_HELP_PREV,
    KB_HIT_HELP_NEXT,
    KB_HIT_BACK
} kb_hit_id;

typedef struct kb_hit_region {
    float x, y, w, h;
    int id;
} kb_hit_region;

typedef struct kb_strike_params {
    double angle, power, tip_x, tip_y, elevation;
    bool is_break;
} kb_strike_params;

enum { KB_HELD_LEFT = 0, KB_HELD_RIGHT, KB_HELD_UP, KB_HELD_DOWN, KB_HELD_COUNT };

typedef struct kb_play {
    bool active;
    bool attract;
    kb_game_type type;
    int challenge;          /* -1 unless playing a trick shot */
    bool cpu[2];
    kb_ai_level level;
    uint8_t breaker;
    uint64_t seed;
    kb_physics_world world;
    kb_pool_state state;
    kb_turn_phase phase;
    double phase_t;

    double aim, power, tip_x, tip_y, elevation;
    double hold_t;          /* how long the current aim key has been held */
    uint32_t hold_key;
    double hold_last;
    int called_pocket;      /* -1 when not calling */
    bool call_manual;
    double place_x, place_y;
    bool place_kitchen;

    kb_pool_shot rec;
    kb_pool_result last;
    bool have_result;
    kb_ai *ai;
    kb_ai_shot ai_shot;
    double think_min;
    double from_aim, from_power;
    double from_place[2];
    kb_strike_params strike;
    double accum;
    bool fast;              /* fast-forward the moving balls */
    bool hurry;             /* the player asked the CPU to get on with it */
    bool skip;              /* run the moving balls straight to rest */

    uint32_t shots[2], pots[2], fouls[2], run[2], best_run[2];
    unsigned challenge_shots, challenge_attempts;
    bool challenge_won;
    uint8_t challenge_stars;

    /* Instant replay of the previous shot. */
    bool have_replay, great_shot;
    kb_physics_world replay_start;
    kb_strike_params replay_strike;
    bool replaying;
    kb_physics_world replay_world;
    double replay_accum, replay_t;

    /* Whole-game replay (kb_session.record): on for 8-ball and 9-ball games
     * recorded from the break; the cue ball as the last shot left it, and
     * the shot in flight. */
    bool recording;
    kb_ball record_cue;
    uint64_t record_tick;
    kb_game_record_shot record_shot;

    /* Practice undo. */
    bool can_undo;
    kb_physics_world undo_world;
    kb_pool_state undo_state;
} kb_play;

typedef struct kb_cam {
    double eye[3], target[3], up[3];
    double want_eye[3], want_target[3], want_up[3];
    float fov, want_fov;
    bool init;
    double yaw_offset, pitch, zoom;
    bool overhead;
} kb_cam;

struct kb_session {
    kb_session_options opt;
    kb_runtime_content content;
    kb_prefs prefs;
    kb_stats stats;
    kb_storage storage;
    bool storage_open, prefs_blocked, stats_blocked, game_blocked;
    bool have_save;
    kb_game_save save;
    kb_game_record record;

    kb_session_screen_id stack[KB_STACK_DEPTH];
    int depth;
    int sel[KB_SCREEN_COUNT];
    int help_page;
    int setup_game, setup_opponent, setup_level;
    int challenge_sel;

    kb_play play;
    kb_cam cam;
    double orbit;

    double px, py;
    bool pointer_visible, left_down, right_down;
    double drag_x, drag_y;
    int left_target;        /* what the left button grabbed */
    kb_hit_region hits[KB_MAX_HITS];
    int hit_count;
    int hover;
    unsigned width, height;

    char banner[64], banner_sub[112];
    double banner_t, banner_len;
    uint32_t banner_rgb;
    kb_scene_flash flashes[KB_SCENE_MAX_FLASHES];
    int flash_count;
    kb_notice notice;

    /* Held keys, driven continuously where the front-end reports releases. */
    struct {
        bool down, fine;
        double since, last;
    } held[KB_HELD_COUNT];
    bool releases_seen;

    kilix_game_audio audio;
    bool audio_ready;
    int roll_voice;
    double roll_level;
    int power_step;
    kb_audio_frame aframe;
    int music;
    kb_audio_runtime_diagnostics adiag;
    bool adiag_reported;

    double time, idle;
    bool quit;
    uint64_t rng;

    kb_image title_art, emblem;
    bool title_loaded, emblem_loaded;
    kb_canvas title_scaled;
};

/* session.c helpers used by the UI */
kb_session_screen_id kb_ses_top(const kb_session *s);
int kb_ses_effective_assist(const kb_session *s);
const char *kb_ses_player_name(const kb_session *s, int player);
bool kb_ses_human_turn(const kb_session *s);
void kb_ses_menu_items(const kb_session *s, kb_session_screen_id screen, const char **items, int *count, int max);
const char *kb_ses_setting_label(const kb_session *s, int row, char *value, size_t cap);
int kb_ses_setting_count(void);

/* session_ui.c */
void kb_ui_draw(kb_session *s, kb_canvas *c);
void kb_ui_add_hit(kb_session *s, float x, float y, float w, float h, int id);
int kb_ui_help_pages(void);

#endif
