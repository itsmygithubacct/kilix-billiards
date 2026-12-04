#include "kb_store.h"

#include "kb_persist.h"
#include "kilix_state_codec.h"

#include <math.h>
#include <string.h>

#define PREFS_MAGIC 0x4b425046u /* KBPF */
#define STATS_MAGIC 0x4b425354u /* KBST */
#define GAME_MAGIC 0x4b424753u  /* KBGS */

static bool write_f64(kilixstate_writer *w, double v)
{
    uint64_t bits = 0;
    if (!isfinite(v)) return false;
    memcpy(&bits, &v, sizeof bits);
    return kilixstate_write_u64(w, bits);
}

static bool read_f64(kilixstate_reader *r, double *v)
{
    uint64_t bits = 0;
    if (!kilixstate_read_u64(r, &bits)) return false;
    memcpy(v, &bits, sizeof bits);
    return isfinite(*v);
}

/* --- preferences -------------------------------------------------------- */

void kb_prefs_default(kb_prefs *p)
{
    if (!p) return;
    memset(p, 0, sizeof *p);
    p->master_volume = 100;
    p->effects_volume = 90;
    p->music_volume = 60;
    p->aim_assist = KB_ASSIST_AUTO;
    p->renderer = KB_RENDERER_PREF_AUTO;
    p->cloth = KB_CLOTH_GREEN;
    p->difficulty = KB_AI_AMATEUR;
    p->opponent = KB_OPPONENT_CPU;
    p->game = KB_GAME_EIGHT_BALL;
    p->show_hints = true;
}

bool kb_prefs_valid(const kb_prefs *p)
{
    return p && p->master_volume <= 100 && p->effects_volume <= 100 && p->music_volume <= 100 &&
           p->aim_assist < KB_ASSIST_PREF_COUNT && p->renderer < KB_RENDERER_PREF_COUNT && p->cloth < KB_CLOTH_COUNT &&
           p->difficulty < KB_AI_LEVEL_COUNT && p->opponent < KB_OPPONENT_COUNT && p->game < KB_GAME_TYPE_COUNT;
}

bool kb_prefs_encode(const kb_prefs *p, uint8_t *dst, size_t cap, size_t *written)
{
    kilixstate_writer w;
    if (written) *written = 0;
    if (!kb_prefs_valid(p) || !dst || !written) return false;
    kilixstate_writer_init(&w, dst, cap);
    bool ok = kilixstate_write_u32(&w, KB_PREFS_VERSION) && kilixstate_write_u32(&w, PREFS_MAGIC) &&
              kilixstate_write_u8(&w, p->master_volume) && kilixstate_write_u8(&w, p->effects_volume) &&
              kilixstate_write_u8(&w, p->music_volume) && kilixstate_write_bool(&w, p->muted) &&
              kilixstate_write_u8(&w, p->aim_assist) && kilixstate_write_u8(&w, p->renderer) &&
              kilixstate_write_u8(&w, p->cloth) && kilixstate_write_u8(&w, p->difficulty) &&
              kilixstate_write_u8(&w, p->opponent) && kilixstate_write_u8(&w, p->game) &&
              kilixstate_write_bool(&w, p->reduced_motion) && kilixstate_write_bool(&w, p->high_contrast) &&
              kilixstate_write_bool(&w, p->show_hints) && kilixstate_write_bool(&w, p->overhead_camera);
    if (!ok) return false;
    size_t used = kilixstate_writer_size(&w);
    if (used > KB_PREFS_ENCODED_SIZE || !kilixstate_write_zeroes(&w, KB_PREFS_ENCODED_SIZE - used)) return false;
    *written = kilixstate_writer_size(&w);
    return true;
}

bool kb_prefs_decode(const uint8_t *src, size_t size, kb_prefs *out)
{
    kilixstate_reader r;
    kb_prefs t;
    uint32_t version = 0, magic = 0;
    if (!src || !out || size != KB_PREFS_ENCODED_SIZE) return false;
    memset(&t, 0, sizeof t);
    kilixstate_reader_init(&r, src, size);
    bool ok = kilixstate_read_u32(&r, &version) && version == KB_PREFS_VERSION && kilixstate_read_u32(&r, &magic) &&
              magic == PREFS_MAGIC && kilixstate_read_u8(&r, &t.master_volume) &&
              kilixstate_read_u8(&r, &t.effects_volume) && kilixstate_read_u8(&r, &t.music_volume) &&
              kilixstate_read_bool(&r, &t.muted) && kilixstate_read_u8(&r, &t.aim_assist) &&
              kilixstate_read_u8(&r, &t.renderer) && kilixstate_read_u8(&r, &t.cloth) &&
              kilixstate_read_u8(&r, &t.difficulty) && kilixstate_read_u8(&r, &t.opponent) &&
              kilixstate_read_u8(&r, &t.game) && kilixstate_read_bool(&r, &t.reduced_motion) &&
              kilixstate_read_bool(&r, &t.high_contrast) && kilixstate_read_bool(&r, &t.show_hints) &&
              kilixstate_read_bool(&r, &t.overhead_camera) && kilixstate_reader_require_zero_tail(&r);
    if (!ok || !kb_prefs_valid(&t)) return false;
    *out = t;
    return true;
}

bool kb_prefs_from_legacy(const uint8_t *src, size_t size, kb_prefs *out)
{
    kb_settings legacy;
    if (!out || !kb_settings_decode(src, size, &legacy)) return false;
    kb_prefs_default(out);
    out->master_volume = legacy.master_volume;
    out->effects_volume = legacy.effects_volume;
    out->muted = legacy.muted;
    out->aim_assist = legacy.show_aim_guide ? KB_ASSIST_AUTO : KB_ASSIST_PREF_OFF;
    out->reduced_motion = legacy.reduced_motion;
    out->high_contrast = legacy.high_contrast;
    return kb_prefs_valid(out);
}

/* --- statistics --------------------------------------------------------- */

void kb_stats_default(kb_stats *s)
{
    if (s) memset(s, 0, sizeof *s);
}

static bool stats_u32s(kb_stats *s, kilixstate_writer *w, kilixstate_reader *r)
{
    uint32_t *fields[] = {&s->local_games, &s->shots,       &s->pots,           &s->fouls,         &s->best_run,
                          &s->win_streak,  &s->best_streak, &s->practice_racks, &s->practice_best};
    for (int g = 0; g < 2; ++g)
        for (int l = 0; l < KB_AI_LEVEL_COUNT; ++l) {
            bool ok = w ? kilixstate_write_u32(w, s->played[g][l]) && kilixstate_write_u32(w, s->won[g][l])
                        : kilixstate_read_u32(r, &s->played[g][l]) && kilixstate_read_u32(r, &s->won[g][l]);
            if (!ok) return false;
        }
    for (size_t i = 0; i < sizeof fields / sizeof fields[0]; ++i)
        if (!(w ? kilixstate_write_u32(w, *fields[i]) : kilixstate_read_u32(r, fields[i]))) return false;
    for (unsigned i = 0; i < KB_CHALLENGE_SLOTS; ++i)
        if (!(w ? kilixstate_write_u8(w, s->stars[i]) : kilixstate_read_u8(r, &s->stars[i]))) return false;
    return true;
}

bool kb_stats_encode(const kb_stats *s, uint8_t *dst, size_t cap, size_t *written)
{
    kilixstate_writer w;
    kb_stats copy;
    if (written) *written = 0;
    if (!s || !dst || !written) return false;
    copy = *s;
    kilixstate_writer_init(&w, dst, cap);
    if (!kilixstate_write_u32(&w, KB_STATS_VERSION) || !kilixstate_write_u32(&w, STATS_MAGIC) ||
        !stats_u32s(&copy, &w, NULL))
        return false;
    size_t used = kilixstate_writer_size(&w);
    if (used > KB_STATS_ENCODED_SIZE || !kilixstate_write_zeroes(&w, KB_STATS_ENCODED_SIZE - used)) return false;
    *written = kilixstate_writer_size(&w);
    return true;
}

bool kb_stats_decode(const uint8_t *src, size_t size, kb_stats *out)
{
    kilixstate_reader r;
    kb_stats t;
    uint32_t version = 0, magic = 0;
    if (!src || !out || size != KB_STATS_ENCODED_SIZE) return false;
    memset(&t, 0, sizeof t);
    kilixstate_reader_init(&r, src, size);
    if (!kilixstate_read_u32(&r, &version) || version != KB_STATS_VERSION || !kilixstate_read_u32(&r, &magic) ||
        magic != STATS_MAGIC || !stats_u32s(&t, NULL, &r) || !kilixstate_reader_require_zero_tail(&r))
        return false;
    for (unsigned i = 0; i < KB_CHALLENGE_SLOTS; ++i)
        if (t.stars[i] > 3) return false;
    *out = t;
    return true;
}

/* --- game save ---------------------------------------------------------- */

bool kb_game_save_valid(const kb_game_save *g)
{
    if (!g) return false;
    const kb_pool_state *s = &g->state;
    if (s->type >= KB_GAME_TYPE_COUNT || s->phase > KB_POOL_GAME_OVER || s->player > 1 || s->players < 1 ||
        s->players > 2 || s->group[0] > KB_GROUP_STRIPES || s->group[1] > KB_GROUP_STRIPES ||
        g->opponent >= KB_OPPONENT_COUNT || g->level >= KB_AI_LEVEL_COUNT || !isfinite(g->aim))
        return false;
    if (s->winner != KB_POOL_NO_PLAYER && s->winner > 1) return false;
    for (unsigned i = 0; i < KB_MAX_BALLS; ++i)
        if (!isfinite(g->balls[i].x) || !isfinite(g->balls[i].y) || fabs(g->balls[i].x) > 2 ||
            fabs(g->balls[i].y) > 2)
            return false;
    return true;
}

static bool game_fields(kb_game_save *g, kilixstate_writer *w, kilixstate_reader *r)
{
    kb_pool_state *s = &g->state;
    uint8_t type = (uint8_t)s->type, phase = (uint8_t)s->phase, g0 = (uint8_t)s->group[0], g1 = (uint8_t)s->group[1];
#define U8(v) (w ? kilixstate_write_u8(w, (v)) : kilixstate_read_u8(r, &(v)))
#define U32(v) (w ? kilixstate_write_u32(w, (v)) : kilixstate_read_u32(r, &(v)))
#define BOOL(v) (w ? kilixstate_write_bool(w, (v)) : kilixstate_read_bool(r, &(v)))
#define F64(v) (w ? write_f64(w, (v)) : read_f64(r, &(v)))
    bool ok = U8(type) && U8(phase) && U8(s->player) && U8(s->players) && U8(g0) && U8(g1) && BOOL(s->kitchen) &&
              U8(s->fouls[0]) && U8(s->fouls[1]) && U8(s->winner) && U32(s->shot_number) && U32(s->visits[0]) &&
              U32(s->visits[1]) && (w ? kilixstate_write_u16(w, s->pocketed) : kilixstate_read_u16(r, &s->pocketed)) &&
              U8(g->opponent) && U8(g->level) &&
              (w ? kilixstate_write_u64(w, g->seed) : kilixstate_read_u64(r, &g->seed)) && F64(g->aim);
    for (int p = 0; ok && p < 2; ++p) ok = U32(g->runs[p]) && U32(g->shots[p]) && U32(g->pots[p]) && U32(g->fouls[p]);
    for (unsigned i = 0; ok && i < KB_MAX_BALLS; ++i)
        ok = BOOL(g->balls[i].active) && F64(g->balls[i].x) && F64(g->balls[i].y);
#undef U8
#undef U32
#undef BOOL
#undef F64
    if (r) {
        s->type = (kb_game_type)type;
        s->phase = (kb_pool_phase)phase;
        s->group[0] = (kb_group)g0;
        s->group[1] = (kb_group)g1;
    }
    return ok;
}

bool kb_game_save_encode(const kb_game_save *g, uint8_t *dst, size_t cap, size_t *written)
{
    kilixstate_writer w;
    kb_game_save copy;
    if (written) *written = 0;
    if (!kb_game_save_valid(g) || !dst || !written) return false;
    copy = *g;
    kilixstate_writer_init(&w, dst, cap);
    if (!kilixstate_write_u32(&w, KB_GAME_SAVE_VERSION) || !kilixstate_write_u32(&w, GAME_MAGIC) ||
        !game_fields(&copy, &w, NULL))
        return false;
    *written = kilixstate_writer_size(&w);
    return true;
}

bool kb_game_save_decode(const uint8_t *src, size_t size, kb_game_save *out)
{
    kilixstate_reader r;
    kb_game_save t;
    uint32_t version = 0, magic = 0;
    if (!src || !out || size > KB_GAME_SAVE_MAX_SIZE) return false;
    memset(&t, 0, sizeof t);
    kilixstate_reader_init(&r, src, size);
    if (!kilixstate_read_u32(&r, &version) || version != KB_GAME_SAVE_VERSION || !kilixstate_read_u32(&r, &magic) ||
        magic != GAME_MAGIC || !game_fields(&t, NULL, &r) || !kilixstate_reader_require_zero_tail(&r) ||
        !kb_game_save_valid(&t))
        return false;
    *out = t;
    return true;
}

void kb_game_save_capture(kb_game_save *g, const kb_physics_world *w)
{
    for (unsigned i = 0; i < KB_MAX_BALLS; ++i) {
        const kb_ball *b = &w->balls[i];
        g->balls[i].active = b->active && !b->pocketed;
        g->balls[i].x = b->position.x;
        g->balls[i].y = b->position.y;
    }
}

void kb_game_save_restore(const kb_game_save *g, kb_physics_world *w)
{
    kb_physics_profile profile = w->profile;
    kb_physics_world_init(w, &profile);
    for (uint8_t i = 0; i < KB_MAX_BALLS; ++i) {
        if (!g->balls[i].active) {
            w->balls[i].active = false;
            w->balls[i].pocketed = i != 0 && (g->state.pocketed & (1u << i));
            continue;
        }
        kb_physics_ball_set(w, i, (kb_vec3){g->balls[i].x, g->balls[i].y, 0});
    }
}

bool kb_game_save_from_legacy(const uint8_t *src, size_t size, const kb_runtime_content *content, kb_game_save *out)
{
    kb_match match;
    kb_physics_world world;
    /* 0.2 saves were made with physics version 1; only the positions and the
     * rules state carry over into the current game. */
    kb_runtime_content legacy = kb_runtime_content_canonical(1u);
    (void)content;
    if (!out || !kb_match_save_decode_content(src, size, &legacy, &match, &world)) return false;
    kb_match_phase phase = match.phase == KB_PHASE_PAUSED ? match.paused_phase : match.phase;
    kb_game_save g;
    memset(&g, 0, sizeof g);
    kb_pool_init(&g.state, KB_GAME_EIGHT_BALL);
    switch (phase) {
    case KB_PHASE_RACKED:
    case KB_PHASE_BREAK_AIM: g.state.phase = KB_POOL_BREAK; break;
    case KB_PHASE_AIM: g.state.phase = KB_POOL_AIM; break;
    case KB_PHASE_BALL_IN_HAND: g.state.phase = KB_POOL_BALL_IN_HAND; break;
    default: return false; /* finished or mid-shot games are not resumed */
    }
    g.state.player = match.current_player > 1 ? 0 : match.current_player;
    g.state.group[0] = match.group[0];
    g.state.group[1] = match.group[1];
    g.state.pocketed = match.pocketed_mask;
    g.state.shot_number = match.shot_number;
    g.state.visits[0] = g.state.visits[1] = 1;
    g.opponent = KB_OPPONENT_HUMAN;
    g.level = KB_AI_AMATEUR;
    g.seed = match.rack_seed;
    g.aim = 1.5707963267948966;
    kb_game_save_capture(&g, &world);
    if (!kb_game_save_valid(&g)) return false;
    *out = g;
    return true;
}

/* --- stores ------------------------------------------------------------- */

static bool open_format(kilixstate_store *store, const char *base, const char *file, size_t max,
                        kilixstate_format format)
{
    kilixstate_options o;
    kilixstate_options_init(&o);
    o.app_id = "kilix-billiards";
    o.filename = file;
    o.base_directory = base;
    o.max_payload = max;
    o.format = format;
    return kilixstate_store_init(store, &o) == KILIXSTATE_OK;
}

static bool open_one(kilixstate_store *store, const char *base, const char *file, size_t max)
{
    return open_format(store, base, file, max, KILIXSTATE_FORMAT_CRC32);
}

void kb_storage_open(kb_storage *st, const char *base)
{
    memset(st, 0, sizeof *st);
    st->prefs_ok = open_one(&st->prefs, base, "preferences.kbst", KB_PREFS_ENCODED_SIZE);
    st->legacy_settings_ok = kb_settings_store_open(&st->legacy_settings, base) == KILIXSTATE_OK;
    st->stats_ok = open_one(&st->stats, base, "statistics.kbst", KB_STATS_ENCODED_SIZE);
    st->game_ok = open_one(&st->game, base, "game.kbsv", KB_GAME_SAVE_MAX_SIZE);
    st->legacy_match_ok = kb_match_store_open(&st->legacy_match, base) == KILIXSTATE_OK;
    st->record_ok = open_format(&st->record, base, "last-game.kbgr", KB_GAME_RECORD_MAX_SIZE, KILIXSTATE_FORMAT_RAW);
}

void kb_storage_close(kb_storage *st)
{
    if (st->prefs_ok) kilixstate_store_close(&st->prefs);
    if (st->legacy_settings_ok) kilixstate_store_close(&st->legacy_settings);
    if (st->stats_ok) kilixstate_store_close(&st->stats);
    if (st->game_ok) kilixstate_store_close(&st->game);
    if (st->legacy_match_ok) kilixstate_store_close(&st->legacy_match);
    if (st->record_ok) kilixstate_store_close(&st->record);
    memset(st, 0, sizeof *st);
}

static kilixstate_result load(kilixstate_store *store, bool ok, uint8_t *buf, size_t cap, size_t *size)
{
    *size = 0;
    if (!ok) return KILIXSTATE_NOT_INITIALIZED;
    return kilixstate_load(store, buf, cap, size);
}

bool kb_storage_load_prefs(kb_storage *st, kb_prefs *p, bool *missing)
{
    uint8_t buf[KB_PREFS_ENCODED_SIZE];
    uint8_t legacy[64];
    size_t n = 0;
    *missing = false;
    kilixstate_result r = load(&st->prefs, st->prefs_ok, buf, sizeof buf, &n);
    if (r == KILIXSTATE_OK) return kb_prefs_decode(buf, n, p);
    if (r != KILIXSTATE_NOT_FOUND) return false;
    r = load(&st->legacy_settings, st->legacy_settings_ok, legacy, sizeof legacy, &n);
    if (r == KILIXSTATE_OK && kb_prefs_from_legacy(legacy, n, p)) return true;
    *missing = true;
    return r == KILIXSTATE_NOT_FOUND || r == KILIXSTATE_NOT_INITIALIZED || r == KILIXSTATE_OK;
}

bool kb_storage_save_prefs(kb_storage *st, const kb_prefs *p)
{
    uint8_t buf[KB_PREFS_ENCODED_SIZE];
    size_t n = 0;
    return st->prefs_ok && kb_prefs_encode(p, buf, sizeof buf, &n) && kilixstate_save(&st->prefs, buf, n) == KILIXSTATE_OK;
}

bool kb_storage_load_stats(kb_storage *st, kb_stats *s, bool *missing)
{
    uint8_t buf[KB_STATS_ENCODED_SIZE];
    size_t n = 0;
    *missing = false;
    kilixstate_result r = load(&st->stats, st->stats_ok, buf, sizeof buf, &n);
    if (r == KILIXSTATE_OK) return kb_stats_decode(buf, n, s);
    *missing = true;
    return r == KILIXSTATE_NOT_FOUND;
}

bool kb_storage_save_stats(kb_storage *st, const kb_stats *s)
{
    uint8_t buf[KB_STATS_ENCODED_SIZE];
    size_t n = 0;
    return st->stats_ok && kb_stats_encode(s, buf, sizeof buf, &n) && kilixstate_save(&st->stats, buf, n) == KILIXSTATE_OK;
}

bool kb_storage_load_game(kb_storage *st, const kb_runtime_content *content, kb_game_save *g, bool *missing)
{
    static uint8_t buf[KB_MATCH_SAVE_MAX_SIZE];
    size_t n = 0;
    *missing = false;
    kilixstate_result r = load(&st->game, st->game_ok, buf, KB_GAME_SAVE_MAX_SIZE, &n);
    if (r == KILIXSTATE_OK) return kb_game_save_decode(buf, n, g);
    if (r != KILIXSTATE_NOT_FOUND) return false;
    r = load(&st->legacy_match, st->legacy_match_ok, buf, sizeof buf, &n);
    if (r == KILIXSTATE_OK && kb_game_save_from_legacy(buf, n, content, g)) {
        /* Migrated once: the old record is retired so it is not resumed twice. */
        (void)kilixstate_remove(&st->legacy_match);
        return true;
    }
    *missing = true;
    return r == KILIXSTATE_NOT_FOUND || r == KILIXSTATE_NOT_INITIALIZED || r == KILIXSTATE_OK;
}

bool kb_storage_save_game(kb_storage *st, const kb_game_save *g)
{
    uint8_t buf[KB_GAME_SAVE_MAX_SIZE];
    size_t n = 0;
    return st->game_ok && kb_game_save_encode(g, buf, sizeof buf, &n) && kilixstate_save(&st->game, buf, n) == KILIXSTATE_OK;
}

bool kb_storage_clear_game(kb_storage *st)
{
    if (!st->game_ok) return false;
    kilixstate_result r = kilixstate_remove(&st->game);
    return r == KILIXSTATE_OK || r == KILIXSTATE_NOT_FOUND;
}

bool kb_storage_save_record(kb_storage *st, const uint8_t *bytes, size_t size)
{
    return st->record_ok && bytes && size && kilixstate_save(&st->record, bytes, size) == KILIXSTATE_OK;
}

bool kb_storage_load_record(kb_storage *st, uint8_t *bytes, size_t cap, size_t *size)
{
    return load(&st->record, st->record_ok, bytes, cap, size) == KILIXSTATE_OK;
}

bool kb_storage_record_path(const kb_storage *st, char *path, size_t cap)
{
    return st->record_ok && kilixstate_store_path(&st->record, path, cap) == KILIXSTATE_OK;
}
