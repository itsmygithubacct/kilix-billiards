#include "kb_persist.h"
#include "kb_profile.h"
#include "kilix_state_codec.h"

#include <math.h>
#include <string.h>

#define KB_SETTINGS_MAGIC 0x4b425354u /* KBST */
#define KB_MATCH_MAGIC 0x4b424d53u /* KBMS */

static bool content_valid(const kb_runtime_content *c) {
    return c && kb_physics_profile_valid(&c->physics) &&
           kb_rules_manifest_v1_matches_canonical(&c->rules_manifest) && kb_table_manifest_v1_matches_canonical(&c->table_manifest) &&
           c->physics_id == kb_physics_profile_hash(&c->physics) &&
           c->rules_id == kb_rules_manifest_v1_identity(&c->rules_manifest) &&
           c->table_id == kb_table_manifest_v1_identity(&c->table_manifest) &&
           c->compatibility_id == kb_content_compatibility_id(
               c->physics_id, c->rules_id, c->table_id);
}

static kb_runtime_content default_content(void) {
    kb_runtime_content c;
    memset(&c, 0, sizeof(c));
    c.physics = kb_physics_default_profile();
    c.rules_manifest = kb_rules_manifest_v1_canonical();
    c.table_manifest = kb_table_manifest_v1_canonical();
    c.physics_id = kb_physics_profile_hash(&c.physics);
    c.rules_id = kb_rules_manifest_v1_identity(&c.rules_manifest);
    c.table_id = kb_table_manifest_v1_identity(&c.table_manifest);
    c.compatibility_id = kb_content_compatibility_id(
        c.physics_id, c.rules_id, c.table_id);
    return c;
}

static bool write_f64(kilixstate_writer *w, double value) {
    uint64_t bits = 0;
    if (!isfinite(value)) return false;
    memcpy(&bits, &value, sizeof(bits));
    return kilixstate_write_u64(w, bits);
}

static bool read_f64(kilixstate_reader *r, double *value) {
    uint64_t bits = 0;
    if (!kilixstate_read_u64(r, &bits)) return false;
    memcpy(value, &bits, sizeof(bits));
    return isfinite(*value);
}

void kb_settings_default(kb_settings *settings) {
    if (!settings) return;
    *settings = (kb_settings){.master_volume=100,.effects_volume=90,
        .muted=false,.show_aim_guide=true,.render_scale=100,
        .reduced_motion=false,.high_contrast=false};
}

bool kb_settings_valid(const kb_settings *s) {
    return s && s->master_volume <= 100u && s->effects_volume <= 100u &&
           s->render_scale >= 50u && s->render_scale <= 200u;
}

bool kb_settings_encode(const kb_settings *s, uint8_t *dst, size_t cap,
                        size_t *written) {
    kilixstate_writer w;
    if (written) *written = 0;
    if (!kb_settings_valid(s) || !dst || !written) return false;
    kilixstate_writer_init(&w, dst, cap);
    if (!kilixstate_write_u32(&w, KB_SETTINGS_VERSION) ||
        !kilixstate_write_u32(&w, KB_SETTINGS_MAGIC) ||
        !kilixstate_write_u8(&w, s->master_volume) ||
        !kilixstate_write_u8(&w, s->effects_volume) ||
        !kilixstate_write_bool(&w, s->muted) ||
        !kilixstate_write_bool(&w, s->show_aim_guide) ||
        !kilixstate_write_u16(&w, s->render_scale) ||
        !kilixstate_write_bool(&w, s->reduced_motion) ||
        !kilixstate_write_bool(&w, s->high_contrast) ||
        !kilixstate_write_zeroes(&w, 4u)) return false;
    *written = kilixstate_writer_size(&w);
    return *written == KB_SETTINGS_ENCODED_SIZE;
}

bool kb_settings_decode(const uint8_t *src, size_t size, kb_settings *out) {
    kilixstate_reader r;
    kb_settings tmp;
    uint32_t version = 0, magic = 0;
    if (!src || !out || size != KB_SETTINGS_ENCODED_SIZE) return false;
    memset(&tmp, 0, sizeof(tmp));
    kilixstate_reader_init(&r, src, size);
    if (!kilixstate_read_u32(&r, &version) ||
        (version != 1u && version != 2u && version != KB_SETTINGS_VERSION) ||
        !kilixstate_read_u32(&r, &magic) || magic != KB_SETTINGS_MAGIC ||
        !kilixstate_read_u8(&r, &tmp.master_volume) ||
        !kilixstate_read_u8(&r, &tmp.effects_volume) ||
        !kilixstate_read_bool(&r, &tmp.muted) ||
        !kilixstate_read_bool(&r, &tmp.show_aim_guide) ||
        !kilixstate_read_u16(&r, &tmp.render_scale)) return false;
    if (version == 1u) tmp.reduced_motion = false;
    else if (!kilixstate_read_bool(&r, &tmp.reduced_motion)) return false;
    if (version < 3u) tmp.high_contrast = false;
    else if (!kilixstate_read_bool(&r, &tmp.high_contrast)) return false;
    if (!kilixstate_reader_require_zero_tail(&r) || !kb_settings_valid(&tmp)) return false;
    *out = tmp;
    return true;
}

static bool write_match(kilixstate_writer *w, const kb_match *m) {
    return kilixstate_write_u8(w, (uint8_t)m->phase) &&
           kilixstate_write_u8(w, (uint8_t)m->paused_phase) &&
           kilixstate_write_u8(w, m->current_player) &&
           kilixstate_write_u8(w, (uint8_t)m->group[0]) &&
           kilixstate_write_u8(w, (uint8_t)m->group[1]) &&
           kilixstate_write_u16(w, m->pocketed_mask) &&
           kilixstate_write_u32(w, m->shot_number) &&
           kilixstate_write_u64(w, m->authority_tick) &&
           kilixstate_write_u64(w, m->rack_seed) &&
           kilixstate_write_u8(w, (uint8_t)m->last_resolution.foul) &&
           kilixstate_write_bool(w, m->last_resolution.legal) &&
           kilixstate_write_bool(w, m->last_resolution.continue_turn) &&
           kilixstate_write_bool(w, m->last_resolution.ball_in_hand) &&
           kilixstate_write_bool(w, m->last_resolution.game_over) &&
           kilixstate_write_u8(w, m->last_resolution.winner) &&
           kilixstate_write_u8(w, (uint8_t)m->last_resolution.assigned_group) &&
           kilixstate_write_u16(w, m->last_resolution.pocketed_mask);
}

static bool read_match(kilixstate_reader *r, kb_match *m) {
    uint8_t phase, paused, g0, g1, foul, assigned;
    kb_match tmp;
    memset(&tmp, 0, sizeof(tmp));
    if (!kilixstate_read_u8(r, &phase) || !kilixstate_read_u8(r, &paused) ||
        !kilixstate_read_u8(r, &tmp.current_player) ||
        !kilixstate_read_u8(r, &g0) || !kilixstate_read_u8(r, &g1) ||
        !kilixstate_read_u16(r, &tmp.pocketed_mask) ||
        !kilixstate_read_u32(r, &tmp.shot_number) ||
        !kilixstate_read_u64(r, &tmp.authority_tick) ||
        !kilixstate_read_u64(r, &tmp.rack_seed) ||
        !kilixstate_read_u8(r, &foul) ||
        !kilixstate_read_bool(r, &tmp.last_resolution.legal) ||
        !kilixstate_read_bool(r, &tmp.last_resolution.continue_turn) ||
        !kilixstate_read_bool(r, &tmp.last_resolution.ball_in_hand) ||
        !kilixstate_read_bool(r, &tmp.last_resolution.game_over) ||
        !kilixstate_read_u8(r, &tmp.last_resolution.winner) ||
        !kilixstate_read_u8(r, &assigned) ||
        !kilixstate_read_u16(r, &tmp.last_resolution.pocketed_mask)) return false;
    if (phase > KB_PHASE_REPLAY_VIEW || paused > KB_PHASE_REPLAY_VIEW ||
        tmp.current_player > 1u || g0 > KB_GROUP_STRIPES || g1 > KB_GROUP_STRIPES ||
        foul > KB_FOUL_INVALID_AUTHORITY || assigned > KB_GROUP_STRIPES ||
        tmp.last_resolution.winner > 1u) return false;
    tmp.phase = (kb_match_phase)phase;
    tmp.paused_phase = (kb_match_phase)paused;
    tmp.group[0] = (kb_group)g0;
    tmp.group[1] = (kb_group)g1;
    tmp.last_resolution.foul = (kb_foul)foul;
    tmp.last_resolution.assigned_group = (kb_group)assigned;
    tmp.journal.first_object = UINT8_MAX;
    tmp.journal.called_pocket = UINT8_MAX;
    *m = tmp;
    return true;
}

static bool write_profile(kilixstate_writer *w, const kb_physics_profile *p) {
    const double values[] = {p->ball_radius, p->ball_mass, p->table_half_width,
        p->table_half_length, p->pocket_radius, p->gravity, p->ball_restitution,
        p->cushion_restitution, p->contact_friction, p->sliding_friction,
        p->rolling_friction, p->spinning_friction, p->slide_speed,
        p->sleep_linear_speed, p->sleep_angular_speed};
    size_t i;
    for (i = 0; i < sizeof(values) / sizeof(values[0]); ++i)
        if (!write_f64(w, values[i])) return false;
    if (!kilixstate_write_u16(w, p->sleep_ticks)) return false;
    return write_f64(w, p->toi_epsilon) && write_f64(w, p->simultaneous_epsilon) &&
           write_f64(w, p->collision_slop) && write_f64(w, p->correction_cap);
}

static bool read_profile(kilixstate_reader *r, kb_physics_profile *p) {
    double values[15];
    size_t i;
    memset(p, 0, sizeof(*p));
    for (i = 0; i < sizeof(values) / sizeof(values[0]); ++i)
        if (!read_f64(r, &values[i])) return false;
    p->ball_radius = values[0]; p->ball_mass = values[1];
    p->table_half_width = values[2]; p->table_half_length = values[3];
    p->pocket_radius = values[4]; p->gravity = values[5];
    p->ball_restitution = values[6]; p->cushion_restitution = values[7];
    p->contact_friction = values[8]; p->sliding_friction = values[9];
    p->rolling_friction = values[10]; p->spinning_friction = values[11];
    p->slide_speed = values[12]; p->sleep_linear_speed = values[13];
    p->sleep_angular_speed = values[14];
    return kilixstate_read_u16(r, &p->sleep_ticks) && read_f64(r, &p->toi_epsilon) &&
           read_f64(r, &p->simultaneous_epsilon) && read_f64(r, &p->collision_slop) &&
           read_f64(r, &p->correction_cap) && kb_physics_profile_valid(p);
}

bool kb_match_save_encode_content(const kb_match *m, const kb_physics_world *world,
                                  const kb_runtime_content *content,
                                  uint8_t *dst, size_t cap, size_t *written) {
    kilixstate_writer w;
    size_t i;
    if (written) *written = 0;
    if (!m || !world || !dst || !written || !content_valid(content) ||
        !kb_physics_world_valid(world) ||
        kb_physics_profile_hash(&world->profile) != content->physics_id ||
        m->phase == KB_PHASE_SHOT_IN_MOTION || m->phase == KB_PHASE_RESOLVE_SHOT) return false;
    kilixstate_writer_init(&w, dst, cap);
    if (!kilixstate_write_u32(&w, KB_MATCH_SAVE_VERSION) ||
        !kilixstate_write_u32(&w, KB_MATCH_MAGIC) ||
        !kilixstate_write_u64(&w, content->compatibility_id) ||
        !kilixstate_write_u64(&w, content->physics_id) ||
        !kilixstate_write_u64(&w, content->rules_id) ||
        !kilixstate_write_u64(&w, content->table_id) || !write_match(&w, m) ||
        !write_profile(&w, &world->profile) || !kilixstate_write_u64(&w, world->tick)) return false;
    for (i = 0; i < KB_MAX_BALLS; ++i) {
        const kb_ball *b = &world->balls[i];
        const double values[] = {b->position.x, b->position.y, b->position.z,
            b->linear_velocity.x, b->linear_velocity.y, b->linear_velocity.z,
            b->angular_velocity.x, b->angular_velocity.y, b->angular_velocity.z,
            b->orientation.x, b->orientation.y, b->orientation.z, b->orientation.w};
        size_t j;
        if (!kilixstate_write_u8(&w, b->id) || !kilixstate_write_u8(&w, b->kind) ||
            !kilixstate_write_bool(&w, b->active) || !kilixstate_write_bool(&w, b->pocketed) ||
            !kilixstate_write_u16(&w, b->sleep_ticks)) return false;
        for (j = 0; j < sizeof(values)/sizeof(values[0]); ++j)
            if (!write_f64(&w, values[j])) return false;
    }
    *written = kilixstate_writer_size(&w);
    return true;
}

bool kb_match_save_encode(const kb_match *m, const kb_physics_world *world,
                          uint8_t *dst, size_t cap, size_t *written) {
    kb_runtime_content content = default_content();
    return kb_match_save_encode_content(m, world, &content, dst, cap, written);
}

bool kb_match_save_decode_content(const uint8_t *src, size_t size,
                                  const kb_runtime_content *expected,
                                  kb_match *m, kb_physics_world *world) {
    kilixstate_reader r;
    kb_match tm;
    kb_physics_world tw;
    uint32_t version, magic;
    uint64_t compatibility = 0, physics = 0, rules = 0, table = 0;
    size_t i;
    if (!src || !m || !world || !content_valid(expected) ||
        size > KB_MATCH_SAVE_MAX_SIZE) return false;
    memset(&tw, 0, sizeof(tw));
    kilixstate_reader_init(&r, src, size);
    if (!kilixstate_read_u32(&r, &version) || (version != 1u && version != KB_MATCH_SAVE_VERSION) ||
        !kilixstate_read_u32(&r, &magic) || magic != KB_MATCH_MAGIC) return false;
    if (version == KB_MATCH_SAVE_VERSION) {
        if (!kilixstate_read_u64(&r, &compatibility) ||
            !kilixstate_read_u64(&r, &physics) ||
            !kilixstate_read_u64(&r, &rules) ||
            !kilixstate_read_u64(&r, &table) || !compatibility || !physics ||
            !rules || !table ||
            compatibility != kb_content_compatibility_id(physics, rules, table) ||
            compatibility != expected->compatibility_id ||
            physics != expected->physics_id || rules != expected->rules_id ||
            table != expected->table_id) return false;
    } else {
        kb_runtime_content defaults = default_content();
        if (expected->compatibility_id != defaults.compatibility_id) return false;
    }
    if (
        !read_match(&r, &tm) || !read_profile(&r, &tw.profile) ||
        !kilixstate_read_u64(&r, &tw.tick)) return false;
    if (kb_physics_profile_hash(&tw.profile) != expected->physics_id) return false;
    for (i = 0; i < KB_MAX_BALLS; ++i) {
        kb_ball *b = &tw.balls[i];
        double *values[] = {&b->position.x, &b->position.y, &b->position.z,
            &b->linear_velocity.x, &b->linear_velocity.y, &b->linear_velocity.z,
            &b->angular_velocity.x, &b->angular_velocity.y, &b->angular_velocity.z,
            &b->orientation.x, &b->orientation.y, &b->orientation.z, &b->orientation.w};
        size_t j;
        if (!kilixstate_read_u8(&r, &b->id) || b->id != i ||
            !kilixstate_read_u8(&r, &b->kind) ||
            !kilixstate_read_bool(&r, &b->active) || !kilixstate_read_bool(&r, &b->pocketed) ||
            !kilixstate_read_u16(&r, &b->sleep_ticks)) return false;
        for (j = 0; j < sizeof(values)/sizeof(values[0]); ++j)
            if (!read_f64(&r, values[j])) return false;
    }
    if (!kilixstate_reader_require_finished(&r) || !kb_physics_world_valid(&tw)) return false;
    *m = tm;
    *world = tw;
    return true;
}

bool kb_match_save_decode(const uint8_t *src, size_t size, kb_match *m,
                          kb_physics_world *world) {
    kb_runtime_content content = default_content();
    return kb_match_save_decode_content(src, size, &content, m, world);
}

static kilixstate_result open_store(kilixstate_store *store, const char *base,
                                    const char *filename, size_t max_payload) {
    kilixstate_options options;
    if (!store) return KILIXSTATE_INVALID;
    kilixstate_options_init(&options);
    options.app_id = "kilix-billiards";
    options.filename = filename;
    options.base_directory = base;
    options.max_payload = max_payload;
    options.format = KILIXSTATE_FORMAT_CRC32;
    return kilixstate_store_init(store, &options);
}

kilixstate_result kb_settings_store_open(kilixstate_store *s, const char *base) {
    return open_store(s, base, "settings.kbst", KB_SETTINGS_ENCODED_SIZE);
}
kilixstate_result kb_match_store_open(kilixstate_store *s, const char *base) {
    return open_store(s, base, "match.kbms", KB_MATCH_SAVE_MAX_SIZE);
}
