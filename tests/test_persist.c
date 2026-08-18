#include "kb_persist.h"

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
    assert(kb_settings_encode(&in, bytes, sizeof(bytes), &written));
    assert(written == sizeof(bytes));
    memset(&out, 0, sizeof(out));
    assert(kb_settings_decode(bytes, written, &out));
    assert(out.master_volume == 100u && out.effects_volume == 90u);
    assert(out.reduced_motion);
    bytes[0] = 1u; bytes[14] = 0u;
    assert(kb_settings_decode(bytes, written, &out));
    assert(!out.reduced_motion); /* Version-one reserved bytes migrate to the default. */
    bytes[0] = 2u;
    bytes[14] = 1u;
    assert(kb_settings_decode(bytes, written, &out));
    bytes[0] = 3u;
    assert(!kb_settings_decode(bytes, written, &out));
    bytes[0] = 1u; bytes[10] = 2u;
    assert(!kb_settings_decode(bytes, written, &out));
}

static void test_match(void) {
    kb_match match, decoded_match;
    kb_physics_world world, decoded_world;
    kb_physics_profile profile = kb_physics_default_profile();
    uint8_t bytes[KB_MATCH_SAVE_MAX_SIZE];
    size_t written = 0;
    kb_match_init(&match, UINT64_C(0x123456789abcdef0));
    match.phase = KB_PHASE_AIM;
    match.current_player = 1u;
    match.group[0] = KB_GROUP_SOLIDS;
    match.group[1] = KB_GROUP_STRIPES;
    match.shot_number = 4u;
    kb_physics_world_init(&world, &profile);
    kb_physics_ball_set(&world, 0u, (kb_vec3){0.125, -0.5, 0.0});
    kb_physics_ball_set(&world, 8u, (kb_vec3){-0.25, 0.75, 0.0});
    world.tick = 1234u;
    assert(kb_match_save_encode(&match, &world, bytes, sizeof(bytes), &written));
    assert(written < sizeof(bytes));
    assert(kb_match_save_decode(bytes, written, &decoded_match, &decoded_world));
    assert(decoded_match.rack_seed == match.rack_seed);
    assert(decoded_match.current_player == 1u && decoded_match.shot_number == 4u);
    assert(decoded_world.tick == 1234u);
    assert(decoded_world.balls[8].position.x == -0.25);
    assert(kb_physics_hash(&decoded_world) == kb_physics_hash(&world));
    bytes[4] ^= 0xffu;
    assert(!kb_match_save_decode(bytes, written, &decoded_match, &decoded_world));
    assert(!kb_match_save_decode(bytes, written - 1u, &decoded_match, &decoded_world));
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
