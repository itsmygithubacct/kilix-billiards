#ifndef KB_SESSION_H
#define KB_SESSION_H

/*
 * The whole game as one backend-neutral state machine: title and menus,
 * the attract-mode demo, matches against the CPU or a second player,
 * practice and trick shots, camera, effects, audio cues and persistence.
 * Front-ends feed it input and elapsed time, then ask it to fill a scene
 * view and draw the 2D overlay for each frame.
 */

#include "kb_actions.h"
#include "kb_canvas.h"
#include "kb_content.h"
#include "kb_game_record.h"
#include "kb_notice.h"
#include "kb_pool.h"
#include "kb_scene.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct kb_session kb_session;

/* Special keys; printable keys use their (lower-case) ASCII code. */
enum {
    KB_KEY_NONE = 0,
    KB_KEY_UP,
    KB_KEY_DOWN,
    KB_KEY_LEFT,
    KB_KEY_RIGHT,
    KB_KEY_ENTER,
    KB_KEY_ESCAPE,
    KB_KEY_TAB,
    KB_KEY_BACKSPACE,
    KB_KEY_PAGE_UP,
    KB_KEY_PAGE_DOWN,
    KB_KEY_HOME,
    KB_KEY_END,
    KB_KEY_F1,
    KB_KEY_SPACE = ' '
};

typedef enum kb_input_kind {
    KB_INPUT_KEY = 0,
    KB_INPUT_POINTER_MOVE,
    KB_INPUT_POINTER_BUTTON,
    KB_INPUT_POINTER_WHEEL,
    KB_INPUT_POINTER_LEAVE,
    KB_INPUT_FOCUS
} kb_input_kind;

typedef struct kb_input {
    kb_input_kind kind;
    uint32_t key;      /* KB_KEY_* or printable ASCII */
    bool pressed;      /* key/button down (false = release) */
    bool repeat;
    bool shift;
    double x, y;       /* pointer, framebuffer pixels */
    int button;        /* 1 left, 2 middle, 3 right */
    double wheel;      /* positive = away from the user */
    bool focused;
} kb_input;

typedef enum kb_launch {
    KB_LAUNCH_TITLE = 0,   /* no arguments: title screen */
    KB_LAUNCH_MATCH,       /* --match: resume, or a new game */
    KB_LAUNCH_PRACTICE,    /* --practice */
    KB_LAUNCH_NEW_GAME     /* explicit --game/--opponent/--difficulty */
} kb_launch;

typedef struct kb_session_options {
    kb_launch launch;
    kb_game_type game;          /* for KB_LAUNCH_NEW_GAME */
    int opponent;               /* -1 = preference, 0 = CPU, 1 = human */
    int difficulty;             /* -1 = preference, else kb_ai_level */
    const kb_runtime_content *content;
    const char *storage_dir;    /* NULL = XDG data directory */
    bool persist;               /* load/save preferences, stats and games */
    bool audio;                 /* open the audio device */
    bool gpu;                   /* rendering through OpenGL (for display) */
    kb_notice_code initial_notice;
    uint64_t seed;
} kb_session_options;

void kb_session_options_default(kb_session_options *options);
kb_session *kb_session_create(const kb_session_options *options);
void kb_session_destroy(kb_session *session);

void kb_session_input(kb_session *session, const kb_input *input);
/* Maps a gamepad action (from kb_input_adapter) onto the keyboard input
 * the game understands. */
bool kb_session_action_input(kb_action action, bool pressed, bool repeat, kb_input *out);
/* Advances the game; dt in seconds.  Returns false on a fatal error. */
bool kb_session_update(kb_session *session, double dt);
/* Builds this frame's 3D view and draws the 2D overlay (which must be
 * width x height; it is cleared first). */
void kb_session_frame(kb_session *session, unsigned width, unsigned height, kb_scene_view *view,
                      kb_canvas *overlay);
bool kb_session_quit_requested(const kb_session *session);
/* The overlay changes on most frames; true when the 3D view also does. */
bool kb_session_animating(const kb_session *session);
/* Saves preferences, statistics and an unfinished game. */
void kb_session_save(kb_session *session);
/* Cloth colour from the current preferences (for headless renders). */
uint32_t kb_session_cloth_rgb(const kb_session *session);

/* Headless driving for tests and screenshots. */
typedef enum kb_session_screen_id {
    KB_SCREEN_TITLE = 0,
    KB_SCREEN_ATTRACT,
    KB_SCREEN_SETUP,
    KB_SCREEN_CHALLENGES,
    KB_SCREEN_SETTINGS,
    KB_SCREEN_HELP,
    KB_SCREEN_STATS,
    KB_SCREEN_GAME,
    KB_SCREEN_PAUSE,
    KB_SCREEN_GAME_OVER,
    KB_SCREEN_COUNT
} kb_session_screen_id;

kb_session_screen_id kb_session_screen(const kb_session *session);
const kb_pool_state *kb_session_pool(const kb_session *session);
const kb_physics_world *kb_session_world(const kb_session *session);
/* The whole-game replay of the current or just-finished 8-ball or 9-ball
 * game, or NULL when it is not being recorded (practice, trick shots, the
 * attract demo, or a resumed game whose replay could not be continued). */
const kb_game_record *kb_session_game_record(const kb_session *session);
bool kb_session_busy(const kb_session *session); /* balls moving or CPU thinking */

#endif
