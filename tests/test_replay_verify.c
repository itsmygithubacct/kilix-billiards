#include "kb_content.h"
#include "kb_game.h"
#include "kb_game_record.h"
#include "kb_session.h"
#include "kb_store.h"
#include "kb_profile.h"
#include "kb_table.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* --- whole-game records from real sessions ------------------------------ */

static void press(kb_session *s, uint32_t key)
{
    kb_input in;
    memset(&in, 0, sizeof in);
    in.kind = KB_INPUT_KEY;
    in.key = key;
    in.pressed = true;
    kb_session_input(s, &in);
}

static void run_for(kb_session *s, double seconds)
{
    for (double t = 0; t < seconds; t += 1.0 / 60.0) assert(kb_session_update(s, 1.0 / 60.0));
}

/* Plays human turns (confirm ball in hand, then shoot at the nearest ball,
 * some at full power) and lets the CPU take its own until max_shots human
 * shots were taken or the game ended. */
static void play_turns(kb_session *s, int max_shots)
{
    for (int i = 0; i < max_shots && kb_session_screen(s) == KB_SCREEN_GAME; ++i) {
        for (int k = 0; k < 4000 && kb_session_busy(s); ++k) assert(kb_session_update(s, 1.0 / 60.0));
        if (kb_session_screen(s) != KB_SCREEN_GAME) break;
        /* With ball in hand these move the cue ball; otherwise they aim. */
        press(s, KB_KEY_LEFT);
        press(s, KB_KEY_LEFT);
        press(s, KB_KEY_ENTER);
        run_for(s, 0.05);
        for (int k = 0; k < (i % 3 == 0 ? 6 : 2); ++k) press(s, KB_KEY_UP);
        if (i % 4 == 1) press(s, 'i'); /* a little follow now and then */
        press(s, KB_KEY_SPACE);
        run_for(s, 0.5);
        for (int k = 0; k < 4000 && kb_session_busy(s); ++k) assert(kb_session_update(s, 1.0 / 60.0));
        run_for(s, 0.5);
    }
}

/* The session's own world and rules state equal a fresh replay of its record. */
static unsigned placed_shots, foul_shots;

static const kb_game_record *check_session_record(kb_session *s, const kb_physics_profile *profile)
{
    static kb_physics_world w;
    kb_pool_state st;
    uint32_t failed = 0;
    const kb_game_record *r = kb_session_game_record(s);
    assert(r && r->count > 0);
    assert(kb_game_record_verify(r, profile, &w, &st, &failed) && failed == UINT32_MAX);
    assert(kb_game_record_state_hash(&w, &st) == kb_game_record_state_hash(kb_session_world(s), kb_session_pool(s)));
    assert(kb_game_record_state_hash(&w, &st) == r->shots[r->count - 1].state_hash);
    unsigned placed = 0, fouls = 0;
    for (uint32_t i = 0; i < r->count; ++i) {
        placed += r->shots[i].placed;
        fouls += r->shots[i].foul != 0;
    }
    placed_shots += placed;
    foul_shots += fouls;
    if (getenv("KB_RECORD_DEBUG"))
        fprintf(stderr, "record: %u shots, %u placed, %u fouls, finished=%d\n", (unsigned)r->count, placed, fouls,
                kb_game_record_finished(r));
    return r;
}

static void test_game_records(void)
{
    static kb_game_record copy, decoded;
    static uint8_t bytes[KB_GAME_RECORD_MAX_SIZE], stored[KB_GAME_RECORD_MAX_SIZE], changed[KB_GAME_RECORD_MAX_SIZE];
    kb_runtime_content content = kb_runtime_content_canonical(KB_PHYSICS_PROFILE_VERSION);
    char rel[] = "build/kb-game-record-XXXXXX", dir[4096];
    assert(mkdtemp(rel) != NULL && realpath(rel, dir) != NULL); /* state stores need an absolute path */
    kb_session_options o;
    kb_session_options_default(&o);
    o.audio = false;
    o.persist = true;
    o.storage_dir = dir;
    o.content = &content;
    o.launch = KB_LAUNCH_NEW_GAME;
    o.game = KB_GAME_EIGHT_BALL;
    o.opponent = 0; /* CPU */
    o.difficulty = 1;
    o.seed = 0x5eed;

    /* An 8-ball game against the CPU, recorded from the break. */
    kb_session *s = kb_session_create(&o);
    assert(s);
    play_turns(s, 5);
    const kb_game_record *r = check_session_record(s, &content.physics);
    assert(r->type == KB_GAME_EIGHT_BALL && r->shots[0].is_break && r->count >= 5);
    uint32_t before = r->count;
    size_t n = 0, m = 0;
    assert(kb_game_record_encode(r, bytes, sizeof bytes, &n));
    assert(n == KB_GAME_RECORD_HEADER_SIZE + (size_t)r->count * KB_GAME_RECORD_SHOT_SIZE);
    assert(kb_game_record_decode(bytes, n, &decoded) && decoded.count == r->count);
    if (getenv("KB_RECORD_EXPORT")) { /* for checking --verify-replay by hand */
        FILE *f = fopen(getenv("KB_RECORD_EXPORT"), "wb");
        assert(f && fwrite(bytes, 1, n, f) == n && fclose(f) == 0);
    }
    assert(kb_game_record_verify(&decoded, &content.physics, NULL, NULL, NULL));
    {
        /* The session saved the same bytes as last-game.kbgr after the shot. */
        kb_storage st;
        kb_storage_open(&st, dir);
        assert(kb_storage_load_record(&st, stored, sizeof stored, &m) && m == n && memcmp(stored, bytes, n) == 0);
        kb_storage_close(&st);
    }

    /* Tampering is caught where it happens. */
    {
        uint32_t at = 0, last = decoded.count - 1u;
        copy = decoded;
        copy.shots[last].angle += 1e-9;
        assert(!kb_game_record_verify(&copy, &content.physics, NULL, NULL, &at) && at == last);
        copy = decoded;
        copy.shots[0].state_hash ^= 1u;
        assert(!kb_game_record_verify(&copy, &content.physics, NULL, NULL, &at) && at == 0);
        copy = decoded;
        copy.shots[last].ticks += 1u;
        assert(!kb_game_record_verify(&copy, &content.physics, NULL, NULL, &at) && at == last);
        copy = decoded;
        copy.rack_seed ^= 1u;
        assert(!kb_game_record_verify(&copy, &content.physics, NULL, NULL, &at) && at == 0);
        kb_runtime_content v2 = kb_runtime_content_canonical(2u);
        assert(!kb_game_record_verify(&decoded, &v2.physics, NULL, NULL, &at) && at == UINT32_MAX);
        /* Malformed bytes never decode. */
        memcpy(changed, bytes, n);
        changed[0] ^= 1u;
        assert(!kb_game_record_decode(changed, n, &copy));
        memcpy(changed, bytes, n);
        changed[8] = 2u; /* unknown version */
        assert(!kb_game_record_decode(changed, n, &copy));
        memcpy(changed, bytes, n);
        changed[40] = 1u; /* reserved header byte */
        assert(!kb_game_record_decode(changed, n, &copy));
        memcpy(changed, bytes, n);
        changed[KB_GAME_RECORD_HEADER_SIZE + 69] = 16u; /* unknown flag */
        assert(!kb_game_record_decode(changed, n, &copy));
        memcpy(changed, bytes, n);
        changed[KB_GAME_RECORD_HEADER_SIZE + 75] = 1u; /* reserved shot byte */
        assert(!kb_game_record_decode(changed, n, &copy));
        memcpy(changed, bytes, n);
        changed[KB_GAME_RECORD_HEADER_SIZE + 8 + 7] = 0x7f; /* power becomes huge */
        assert(!kb_game_record_decode(changed, n, &copy));
        assert(!kb_game_record_decode(bytes, n - 1u, &copy));
        assert(!kb_game_record_decode(bytes, n + KB_GAME_RECORD_SHOT_SIZE, &copy));
        assert(!kb_game_record_is_encoded(bytes, 4));
        copy = decoded;
        copy.shots[0].game_over = true;
        copy.shots[0].winner = 0;
        copy.shots[0].continue_turn = false;
        assert(kb_game_record_encoded_size(&copy) == 0); /* a game-over shot must be last */
    }

    /* Quit mid-game and resume: recording continues from the stored replay. */
    kb_session_destroy(s);
    o.launch = KB_LAUNCH_MATCH;
    s = kb_session_create(&o);
    assert(s);
    r = kb_session_game_record(s);
    assert(r && r->count == before);
    play_turns(s, 3);
    r = check_session_record(s, &content.physics);
    assert(r->count > before);
    kb_session_destroy(s);

    /* 9-ball is recorded too. */
    o.launch = KB_LAUNCH_NEW_GAME;
    o.game = KB_GAME_NINE_BALL;
    o.seed = 0x9ba11;
    s = kb_session_create(&o);
    assert(s);
    play_turns(s, 30);
    r = check_session_record(s, &content.physics);
    assert(r->type == KB_GAME_NINE_BALL);
    /* Fouls gave ball in hand and the cue ball was placed before shots. */
    assert(foul_shots > 0 && placed_shots > 0);
    kb_session_destroy(s);

    /* Practice is not recorded. */
    o.launch = KB_LAUNCH_PRACTICE;
    s = kb_session_create(&o);
    assert(s && kb_session_game_record(s) == NULL);
    kb_session_destroy(s);

    {
        static const char *const files[] = {"last-game.kbgr", "game.kbsv", "preferences.kbst", "statistics.kbst"};
        char path[4400];
        for (size_t i = 0; i < sizeof files / sizeof files[0]; ++i) {
            (void)snprintf(path, sizeof path, "%s/kilix-billiards/%s", dir, files[i]);
            (void)remove(path);
        }
        (void)snprintf(path, sizeof path, "%s/kilix-billiards", dir);
        (void)rmdir(path);
        (void)rmdir(dir);
    }
}

int main(void) {
    const uint64_t seed=UINT64_C(0x1020304050607080);
    const uint32_t limit=KB_PHYSICS_HZ*30u;
    kb_physics_world world,verified_world;
    kb_match match,verified_match;
    kb_replay replay,decoded,tampered;
    kb_shot_command_v1 miss={.aim_turns=0,.power=26000};
    kb_shot_command_v1 followup={.aim_turns=16384,.power=52000,.tip_x=1200,.tip_y=2400};
    uint8_t bytes[KB_REPLAY_HEADER_SIZE+2u*KB_REPLAY_RECORD_SIZE];
    size_t written=0;
    uint32_t failed=UINT32_MAX;
    kb_runtime_content content={0},mismatch;

    content.physics=kb_physics_default_profile();content.physics.rolling_friction=.013;
    content.rules_manifest=kb_rules_manifest_v1_canonical();content.table_manifest=kb_table_manifest_v1_canonical();
    content.physics_id=kb_physics_profile_hash(&content.physics);
    content.rules_id=kb_rules_manifest_v1_identity(&content.rules_manifest);content.table_id=kb_table_manifest_v1_identity(&content.table_manifest);
    content.compatibility_id=kb_content_compatibility_id(content.physics_id,content.rules_id,content.table_id);
    assert(kb_game_begin_profile(&world,&match,seed,&content.physics));
    assert(kb_game_replay_init_content(&replay,seed,&content));
    assert(kb_game_replay_record_shot_content(&replay,&world,&match,&miss,UINT8_MAX,&content,limit));
    assert(replay.count==1&&replay.records[0].resolution.ball_in_hand);
    assert(match.phase==KB_PHASE_BALL_IN_HAND);

    kb_physics_ball_set(&world,0,(kb_vec3){0,-.64,world.profile.ball_radius});
    assert(kb_game_replay_record_shot_content(&replay,&world,&match,&followup,UINT8_MAX,&content,limit));
    assert(replay.count==2&&replay.records[1].has_cue_placement);
    assert(kb_game_replay_verify_content(&replay,&content,&verified_world,&verified_match,limit,&failed));
    assert(failed==UINT32_MAX);
    assert(kb_game_authority_hash_content(&verified_world,&verified_match,&content)==
           kb_game_authority_hash_content(&world,&match,&content));

    assert(kb_replay_encode(&replay,bytes,sizeof(bytes),&written));
    assert(written==sizeof(bytes)&&kb_replay_decode(bytes,written,&decoded));
    assert(kb_game_replay_verify_content(&decoded,&content,NULL,NULL,limit,&failed));
    {uint8_t changed[sizeof bytes];size_t base=KB_REPLAY_HEADER_SIZE;
#define REJECT_BYTE(offset,value) do{memcpy(changed,bytes,sizeof changed);changed[(offset)]=(uint8_t)(value);assert(!kb_replay_decode(changed,sizeof changed,&tampered));}while(0)
     REJECT_BYTE(16,bytes[16]^1u);       /* Compatibility/header identity. */
     memcpy(changed,bytes,sizeof changed);changed[base+2]=changed[base+3]=0;assert(!kb_replay_decode(changed,sizeof changed,&tampered));
     REJECT_BYTE(base+9,0xff);           /* Elevation exceeds authority limit. */
     REJECT_BYTE(base+10,KB_POCKET_COUNT);REJECT_BYTE(base+11,2);
     REJECT_BYTE(base+44,0xff);REJECT_BYTE(base+45,2);REJECT_BYTE(base+46,2);
     REJECT_BYTE(base+47,2);REJECT_BYTE(base+48,2);REJECT_BYTE(base+49,2);
     REJECT_BYTE(base+50,3);REJECT_BYTE(base+53,1);
     memcpy(changed,bytes,sizeof changed);memset(changed+base+28,0,8);assert(!kb_replay_decode(changed,sizeof changed,&tampered));
#undef REJECT_BYTE
    }

    mismatch=content;mismatch.physics=kb_physics_default_profile();mismatch.physics_id=kb_physics_profile_hash(&mismatch.physics);
    mismatch.compatibility_id=kb_content_compatibility_id(mismatch.physics_id,mismatch.rules_id,mismatch.table_id);
    failed=0;assert(!kb_game_replay_verify_content(&decoded,&mismatch,NULL,NULL,limit,&failed));
    assert(failed==UINT32_MAX); /* Profile mismatch fails before record zero. */
    {kb_runtime_content changed=content;uint64_t authority=kb_game_authority_hash_content(&world,&match,&content);
     changed.rules_id^=1u;assert(kb_game_authority_hash_content(&world,&match,&changed)==0);
     changed=content;changed.table_id^=1u;assert(kb_game_authority_hash_content(&world,&match,&changed)==0);
     changed=content;changed.compatibility_id^=1u;assert(kb_game_authority_hash_content(&world,&match,&changed)==0);
     assert(authority&&authority!=kb_game_authority_hash(&world,&match));}
    assert(!kb_game_replay_verify(&decoded,NULL,NULL,limit,&failed)); /* Default wrapper cannot mis-replay custom physics. */

    tampered=decoded;tampered.records[0].command.aim_turns++;
    assert(!kb_game_replay_verify_content(&tampered,&content,NULL,NULL,limit,&failed)&&failed==0);
    tampered=decoded;tampered.records[1].pre_hash^=1u;
    assert(!kb_game_replay_verify_content(&tampered,&content,NULL,NULL,limit,&failed)&&failed==1);
    tampered=decoded;tampered.records[1].post_hash^=1u;
    assert(!kb_game_replay_verify_content(&tampered,&content,NULL,NULL,limit,&failed)&&failed==1);
    tampered=decoded;tampered.records[1].resolution.foul=KB_FOUL_INVALID_AUTHORITY;
    assert(!kb_game_replay_verify_content(&tampered,&content,NULL,NULL,limit,&failed)&&failed==1);
    tampered=decoded;tampered.records[1].cue_x=.61;
    assert(!kb_game_replay_verify_content(&tampered,&content,NULL,NULL,limit,&failed)&&failed==1);
    tampered=decoded;tampered.header.physics_hash^=1u;
    assert(!kb_game_replay_verify_content(&tampered,&content,NULL,NULL,limit,&failed));
    tampered=decoded;tampered.header.rules_hash^=1u;tampered.header.compatibility_id=
        kb_content_compatibility_id(tampered.header.physics_hash,tampered.header.rules_hash,tampered.header.table_hash);
    failed=0;assert(!kb_game_replay_verify_content(&tampered,&content,NULL,NULL,limit,&failed)&&failed==UINT32_MAX);
    tampered=decoded;tampered.header.table_hash^=1u;tampered.header.compatibility_id=
        kb_content_compatibility_id(tampered.header.physics_hash,tampered.header.rules_hash,tampered.header.table_hash);
    failed=0;assert(!kb_game_replay_verify_content(&tampered,&content,NULL,NULL,limit,&failed)&&failed==UINT32_MAX);

    tampered=decoded;tampered.records[0].command.elevation=12001;
    assert(!kb_replay_encode(&tampered,bytes,sizeof bytes,&written));
    tampered=decoded;tampered.records[0].has_cue_placement=false;tampered.records[0].cue_x=.1;
    assert(!kb_replay_encode(&tampered,bytes,sizeof bytes,&written));
    tampered=decoded;tampered.records[0].resolution.legal=!tampered.records[0].resolution.legal;
    assert(!kb_replay_encode(&tampered,bytes,sizeof bytes,&written));

    bytes[8]^=1u; /* Required replay format version. */
    memset(&tampered,0,sizeof(tampered));
    assert(!kb_replay_decode(bytes,written,&tampered));
    /* Replays recorded with physics v1 keep verifying against v1 content, and
     * a replay never verifies against the other version's content. */
    for (unsigned version = 1; version <= 2; ++version) {
        kb_runtime_content own = kb_runtime_content_canonical(version), other = kb_runtime_content_canonical(3u - version);
        kb_replay rec;
        kb_shot_command_v1 brk = {16384, 65535, 0, 0, 0};
        uint32_t at = 0;
        assert(kb_game_begin_profile(&world, &match, 1337, &own.physics));
        assert(kb_game_replay_init_content(&rec, 1337, &own));
        assert(kb_game_replay_record_shot_content(&rec, &world, &match, &brk, 255, &own, limit));
        assert(kb_game_replay_verify_content(&rec, &own, &verified_world, &verified_match, limit, &at));
        assert(kb_physics_hash(&verified_world) == kb_physics_hash(&world));
        assert(!kb_game_replay_verify_content(&rec, &other, NULL, NULL, limit, &at));
    }
    test_game_records();
    puts("replay verify tests passed (match replays and whole-game records)");
    return 0;
}
