#include "kb_persist.h"
#include "kb_profile.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void test_settings(void) {
    kb_settings in, out;
    uint8_t bytes[KB_SETTINGS_ENCODED_SIZE];
    size_t written = 0;
    kb_settings_default(&in);
    in.reduced_motion = true;
    in.high_contrast = true;
    in.render_scale = 150u;
    assert(kb_settings_encode(&in, bytes, sizeof(bytes), &written));
    assert(written == sizeof(bytes));
    memset(&out, 0, sizeof(out));
    assert(kb_settings_decode(bytes, written, &out));
    assert(out.master_volume == 100u && out.effects_volume == 90u);
    assert(out.reduced_motion && out.high_contrast && out.render_scale == 150u);
    bytes[0] = 1u; bytes[14] = 0u; bytes[15] = 0u;
    assert(kb_settings_decode(bytes, written, &out));
    assert(!out.reduced_motion && !out.high_contrast); /* V1 reserved bytes migrate to defaults. */
    bytes[0] = 2u;
    bytes[14] = 1u;
    assert(kb_settings_decode(bytes, written, &out));
    assert(out.reduced_motion && !out.high_contrast);
    bytes[0] = 3u; bytes[15] = 1u;
    assert(kb_settings_decode(bytes, written, &out)&&out.high_contrast);
    bytes[0] = 4u;
    assert(!kb_settings_decode(bytes, written, &out));
    bytes[0] = 1u; bytes[10] = 2u;
    assert(!kb_settings_decode(bytes, written, &out));
}

/* match.kbms is the 0.2 format, whose default content uses physics v1. */
static kb_runtime_content make_content(double rolling_friction) {
    kb_runtime_content c;
    memset(&c, 0, sizeof(c));
    c.physics = kb_physics_profile_v1();
    c.physics.rolling_friction = rolling_friction;
    c.rules_manifest = kb_rules_manifest_v1_canonical();
    c.table_manifest = kb_table_manifest_v1_canonical();
    c.physics_id = kb_physics_profile_hash(&c.physics);
    c.rules_id = kb_rules_manifest_v1_identity(&c.rules_manifest);
    c.table_id = kb_table_manifest_v1_identity(&c.table_manifest);
    c.compatibility_id = kb_content_compatibility_id(
        c.physics_id, c.rules_id, c.table_id);
    return c;
}

static void assert_decode_unchanged(const uint8_t *bytes, size_t size,
                                    const kb_runtime_content *content) {
    kb_match match, before_match;
    kb_physics_world world, before_world;
    memset(&match, 0xa5, sizeof(match));
    memset(&world, 0x5a, sizeof(world));
    before_match = match;
    before_world = world;
    assert(!kb_match_save_decode_content(bytes, size, content, &match, &world));
    assert(memcmp(&match, &before_match, sizeof(match)) == 0);
    assert(memcmp(&world, &before_world, sizeof(world)) == 0);
}

static void test_match(void) {
    kb_match match, decoded_match;
    kb_physics_world world, decoded_world;
    kb_runtime_content content = make_content(0.013);
    kb_runtime_content mismatch = content;
    kb_runtime_content defaults = make_content(
        kb_physics_profile_v1().rolling_friction);
    uint8_t bytes[KB_MATCH_SAVE_MAX_SIZE], mutated[KB_MATCH_SAVE_MAX_SIZE];
    uint8_t legacy[KB_MATCH_SAVE_MAX_SIZE];
    size_t written = 0;
    kb_match_init(&match, UINT64_C(0x123456789abcdef0));
    match.phase = KB_PHASE_AIM;
    match.current_player = 1u;
    match.group[0] = KB_GROUP_SOLIDS;
    match.group[1] = KB_GROUP_STRIPES;
    match.shot_number = 4u;
    kb_physics_world_init(&world, &content.physics);
    kb_physics_ball_set(&world, 0u, (kb_vec3){0.125, -0.5, 0.0});
    kb_physics_ball_set(&world, 8u, (kb_vec3){-0.25, 0.75, 0.0});
    world.tick = 1234u;
    assert(kb_match_save_encode_content(&match, &world, &content,
                                        bytes, sizeof(bytes), &written));
    assert(written < sizeof(bytes));
    assert(kb_match_save_decode_content(bytes, written, &content,
                                        &decoded_match, &decoded_world));
    assert(decoded_match.rack_seed == match.rack_seed);
    assert(decoded_match.current_player == 1u && decoded_match.shot_number == 4u);
    assert(decoded_world.tick == 1234u);
    assert(decoded_world.balls[8].position.x == -0.25);
    assert(kb_physics_hash(&decoded_world) == kb_physics_hash(&world));
    mismatch.table_manifest.capture_radius_ball_scale += 0.01;
    mismatch.table_id = kb_table_manifest_v1_identity(&mismatch.table_manifest);
    mismatch.compatibility_id = kb_content_compatibility_id(
        mismatch.physics_id, mismatch.rules_id, mismatch.table_id);
    assert_decode_unchanged(bytes, written, &mismatch);
    {
        kb_runtime_content invalid = content;
        size_t rejected_written = 99u;
        invalid.physics_id ^= 1u;
        assert_decode_unchanged(bytes, written, &invalid);
        assert(!kb_match_save_encode_content(&match, &world, &invalid,
                                             mutated, sizeof(mutated),
                                             &rejected_written));
        assert(rejected_written == 0u);
    }
    assert_decode_unchanged(bytes, written - 1u, &content);
    memcpy(mutated, bytes, written); mutated[written] = 0u;
    assert_decode_unchanged(mutated, written + 1u, &content);

    /* Every content ID and the derived compatibility ID is authenticated. */
    {
        const size_t offsets[] = {8u, 16u, 24u, 32u};
        size_t i;
        for (i = 0; i < sizeof(offsets)/sizeof(offsets[0]); ++i) {
            memcpy(mutated, bytes, written);
            mutated[offsets[i]] ^= 1u;
            assert_decode_unchanged(mutated, written, &content);
            memcpy(mutated, bytes, written);
            memset(mutated + offsets[i], 0, 8u);
            assert_decode_unchanged(mutated, written, &content);
        }
    }
    memcpy(mutated, bytes, written); mutated[0] = 3u;
    assert_decode_unchanged(mutated, written, &content);
    memcpy(mutated, bytes, written); mutated[4] ^= 1u;
    assert_decode_unchanged(mutated, written, &content);
    /* The embedded profile is independently bound to physics_id. */
    memcpy(mutated, bytes, written); mutated[76] ^= 1u;
    assert_decode_unchanged(mutated, written, &content);

    /* V1 migration removes the v2 ID block and is default-content-only. */
    assert(written > 40u);
    memcpy(legacy, bytes, 8u);
    legacy[0] = 1u; legacy[1] = 0u; legacy[2] = 0u; legacy[3] = 0u;
    memcpy(legacy + 8u, bytes + 40u, written - 40u);
    assert_decode_unchanged(legacy, written - 32u, &content);

    kb_physics_world_init(&world, &defaults.physics);
    kb_physics_ball_set(&world, 0u, (kb_vec3){0.125, -0.5, 0.0});
    assert(kb_match_save_encode_content(&match, &world, &defaults,
                                        bytes, sizeof(bytes), &written));
    memcpy(legacy, bytes, 8u);
    legacy[0] = 1u; legacy[1] = 0u; legacy[2] = 0u; legacy[3] = 0u;
    memcpy(legacy + 8u, bytes + 40u, written - 40u);
    assert(kb_match_save_decode_content(legacy, written - 32u, &defaults,
                                        &decoded_match, &decoded_world));

    /* Legacy wrappers now write v2/default content and still read v1/default. */
    assert(kb_match_save_encode(&match, &world, bytes, sizeof(bytes), &written));
    assert(kb_match_save_decode(bytes, written, &decoded_match, &decoded_world));
    memcpy(legacy, bytes, 8u); legacy[0] = 1u;
    memcpy(legacy + 8u, bytes + 40u, written - 40u);
    assert(kb_match_save_decode(legacy, written - 32u,
                                &decoded_match, &decoded_world));
}

static void test_store(void) {
    char root[] = "/tmp/kb-persist-XXXXXX";
    kilixstate_store store;
    kb_settings settings;
    uint8_t bytes[KB_SETTINGS_ENCODED_SIZE], loaded[KB_SETTINGS_ENCODED_SIZE];
    size_t written, loaded_size = 0;
    assert(mkdtemp(root) != NULL);
    kb_settings_default(&settings);
    assert(kb_settings_encode(&settings, bytes, sizeof(bytes), &written));
    assert(kb_settings_store_open(&store, root) == KILIXSTATE_OK);
    assert(kilixstate_save(&store, bytes, written) == KILIXSTATE_OK);
    assert(kilixstate_load(&store, loaded, sizeof(loaded), &loaded_size) == KILIXSTATE_OK);
    assert(loaded_size == written && memcmp(bytes, loaded, written) == 0);
    assert(kilixstate_remove(&store) == KILIXSTATE_OK);
    kilixstate_store_close(&store);
    {
        char app[128];
        assert(snprintf(app, sizeof(app), "%s/kilix-billiards", root) > 0);
        assert(rmdir(app) == 0);
    }
    assert(rmdir(root) == 0);
}

int main(void) {
    test_settings();
    test_match();
    test_store();
    return 0;
}
