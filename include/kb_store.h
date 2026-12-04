#ifndef KB_STORE_H
#define KB_STORE_H

/*
 * Version-4 preferences, lifetime statistics and the resumable game save.
 * Earlier settings (v1-v3) and match saves (v2) are migrated on first load.
 */

#include "kb_ai.h"
#include "kb_content.h"
#include "kb_game_record.h"
#include "kb_physics.h"
#include "kb_pool.h"
#include "kilix_state.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KB_PREFS_VERSION 4u
#define KB_PREFS_ENCODED_SIZE 48u
#define KB_STATS_VERSION 1u
#define KB_STATS_ENCODED_SIZE 320u
#define KB_GAME_SAVE_VERSION 3u
#define KB_GAME_SAVE_MAX_SIZE 1024u
#define KB_CHALLENGE_SLOTS 24u

typedef enum kb_assist_pref {
    KB_ASSIST_AUTO = 0,
    KB_ASSIST_PREF_OFF,
    KB_ASSIST_PREF_BASIC,
    KB_ASSIST_PREF_FULL,
    KB_ASSIST_PREF_COUNT
} kb_assist_pref;

typedef enum kb_renderer_pref {
    KB_RENDERER_PREF_AUTO = 0,
    KB_RENDERER_PREF_GPU,
    KB_RENDERER_PREF_TERMINAL,
    KB_RENDERER_PREF_COUNT
} kb_renderer_pref;

typedef enum kb_cloth {
    KB_CLOTH_GREEN = 0,
    KB_CLOTH_BLUE,
    KB_CLOTH_BURGUNDY,
    KB_CLOTH_SLATE,
    KB_CLOTH_COUNT
} kb_cloth;

typedef enum kb_opponent {
    KB_OPPONENT_CPU = 0,
    KB_OPPONENT_HUMAN,
    KB_OPPONENT_COUNT
} kb_opponent;

typedef struct kb_prefs {
    uint8_t master_volume;  /* 0..100 */
    uint8_t effects_volume; /* 0..100 */
    uint8_t music_volume;   /* 0..100 */
    bool muted;
    uint8_t aim_assist;     /* kb_assist_pref */
    uint8_t renderer;       /* kb_renderer_pref, used when no --renderer flag */
    uint8_t cloth;          /* kb_cloth */
    uint8_t difficulty;     /* kb_ai_level for new CPU games */
    uint8_t opponent;       /* kb_opponent */
    uint8_t game;           /* kb_game_type last chosen */
    bool reduced_motion;
    bool high_contrast;
    bool show_hints;
    bool overhead_camera;   /* start shots from the top-down view */
} kb_prefs;

typedef struct kb_stats {
    uint32_t played[2][KB_AI_LEVEL_COUNT]; /* [8-ball, 9-ball][level] vs CPU */
    uint32_t won[2][KB_AI_LEVEL_COUNT];
    uint32_t local_games;
    uint32_t shots, pots, fouls;
    uint32_t best_run;        /* most balls in one visit */
    uint32_t win_streak, best_streak;
    uint32_t practice_racks;
    uint32_t practice_best;   /* fewest shots to clear a practice rack */
    uint8_t stars[KB_CHALLENGE_SLOTS];
} kb_stats;

typedef struct kb_saved_ball {
    bool active;
    double x, y;
} kb_saved_ball;

typedef struct kb_game_save {
    kb_pool_state state;
    uint8_t opponent;   /* kb_opponent */
    uint8_t level;      /* kb_ai_level */
    uint64_t seed;
    double aim;
    kb_saved_ball balls[KB_MAX_BALLS];
    uint32_t runs[2];   /* current visit run per player */
    uint32_t shots[2], pots[2], fouls[2];
} kb_game_save;

void kb_prefs_default(kb_prefs *prefs);
bool kb_prefs_valid(const kb_prefs *prefs);
bool kb_prefs_encode(const kb_prefs *prefs, uint8_t *dst, size_t capacity, size_t *written);
bool kb_prefs_decode(const uint8_t *src, size_t size, kb_prefs *out);
/* Builds preferences from a legacy (v1-v3) settings record. */
bool kb_prefs_from_legacy(const uint8_t *src, size_t size, kb_prefs *out);

void kb_stats_default(kb_stats *stats);
bool kb_stats_encode(const kb_stats *stats, uint8_t *dst, size_t capacity, size_t *written);
bool kb_stats_decode(const uint8_t *src, size_t size, kb_stats *out);

bool kb_game_save_valid(const kb_game_save *save);
bool kb_game_save_encode(const kb_game_save *save, uint8_t *dst, size_t capacity, size_t *written);
bool kb_game_save_decode(const uint8_t *src, size_t size, kb_game_save *out);
/* Converts a v2 local 8-ball match save into a v3 hot-seat game. */
bool kb_game_save_from_legacy(const uint8_t *src, size_t size, const kb_runtime_content *content,
                              kb_game_save *out);
void kb_game_save_capture(kb_game_save *save, const kb_physics_world *world);
void kb_game_save_restore(const kb_game_save *save, kb_physics_world *world);

/* Persistent stores below base_directory (NULL for XDG data storage). */
typedef struct kb_storage {
    kilixstate_store prefs, legacy_settings, stats, game, legacy_match, record;
    bool prefs_ok, legacy_settings_ok, stats_ok, game_ok, legacy_match_ok, record_ok;
} kb_storage;

void kb_storage_open(kb_storage *storage, const char *base_directory);
void kb_storage_close(kb_storage *storage);
/* Each load returns true on success and sets *missing when nothing was
 * stored; false means the data exists but could not be read. */
bool kb_storage_load_prefs(kb_storage *storage, kb_prefs *prefs, bool *missing);
bool kb_storage_save_prefs(kb_storage *storage, const kb_prefs *prefs);
bool kb_storage_load_stats(kb_storage *storage, kb_stats *stats, bool *missing);
bool kb_storage_save_stats(kb_storage *storage, const kb_stats *stats);
bool kb_storage_load_game(kb_storage *storage, const kb_runtime_content *content, kb_game_save *save,
                          bool *missing);
bool kb_storage_save_game(kb_storage *storage, const kb_game_save *save);
bool kb_storage_clear_game(kb_storage *storage);
/* The whole-game replay of the latest game, last-game.kbgr: the raw
 * kb_game_record encoding, so the file itself is the export. */
bool kb_storage_save_record(kb_storage *storage, const uint8_t *bytes, size_t size);
bool kb_storage_load_record(kb_storage *storage, uint8_t *bytes, size_t capacity, size_t *size);
/* Full path of last-game.kbgr, for messages. */
bool kb_storage_record_path(const kb_storage *storage, char *path, size_t capacity);

#endif
