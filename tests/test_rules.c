#include "kb_game.h"
#include "kb_table.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static kb_journal_event event(uint8_t kind, uint8_t a, uint8_t b, uint32_t tick) {
    kb_journal_event e = {tick, 0, kind, a, b};
    return e;
}

static void begin_aim(kb_match *m) {
    kb_match_init(m, 7);
    assert(kb_match_transition(m, KB_PHASE_BREAK_AIM));
}

static void test_shot_quantization(void) {
    kb_shot_command_v1 c;
    assert(kb_shot_from_ui(-0.25, 0.5, 0.25, -0.25, 0.5, 1000, &c));
    assert(c.aim_turns == 49152 && c.power == 32768 && c.elevation == 500);
    assert(kb_shot_command_valid(&c, 1000));
    assert(!kb_shot_from_ui(0, 0, 0, 0, 0, 1000, &c));
    assert(!kb_shot_from_ui(NAN, .5, 0, 0, 0, 1000, &c));
    assert(!kb_shot_from_ui(0, .5, 1, 1, 0, 1000, &c));
}

static void test_rack(void) {
    uint8_t a[15], b[15]; bool seen[16] = {false};
    kb_rack_order(123, a); kb_rack_order(123, b);
    assert(memcmp(a, b, sizeof(a)) == 0 && a[0] == 1 && a[4] == 8);
    assert((a[10] <= 7 && a[14] >= 9) || (a[14] <= 7 && a[10] >= 9));
    for (size_t i = 0; i < 15; ++i) { assert(a[i] >= 1 && a[i] <= 15 && !seen[a[i]]); seen[a[i]] = true; }
}

static void test_illegal_break(void) {
    kb_match m; begin_aim(&m); assert(kb_match_begin_shot(&m, UINT8_MAX));
    assert(kb_match_record_event(&m, event(KB_JOURNAL_EVENT_BALL_CONTACT, 0, 1, 1)));
    assert(kb_match_record_event(&m, event(KB_JOURNAL_EVENT_CUSHION, 1, 0, 2)));
    assert(kb_match_finish_shot(&m));
    assert(m.last_resolution.foul == KB_FOUL_ILLEGAL_BREAK);
    assert(m.phase == KB_PHASE_BALL_IN_HAND && m.current_player == 1);
}

static void test_assignment_and_continuation(void) {
    kb_match m; begin_aim(&m); m.shot_number = 1; m.phase = KB_PHASE_AIM;
    assert(kb_match_begin_shot(&m, UINT8_MAX));
    assert(kb_match_record_event(&m, event(KB_JOURNAL_EVENT_BALL_CONTACT, 0, 3, 1)));
    assert(kb_match_record_event(&m, event(KB_JOURNAL_EVENT_POCKET, 3, 2, 2)));
    assert(kb_match_finish_shot(&m));
    assert(m.group[0] == KB_GROUP_SOLIDS && m.group[1] == KB_GROUP_STRIPES);
    assert(m.current_player == 0 && m.phase == KB_PHASE_AIM);
}

static void test_open_table_eight_is_wrong_first_ball(void) {
    kb_match m; begin_aim(&m); m.shot_number = 1; m.phase = KB_PHASE_AIM;
    assert(kb_match_begin_shot(&m, UINT8_MAX));
    assert(kb_match_record_event(&m, event(KB_JOURNAL_EVENT_BALL_CONTACT, 0, 8, 1)));
    assert(kb_match_record_event(&m, event(KB_JOURNAL_EVENT_CUSHION, 8, 0, 2)));
    assert(kb_match_finish_shot(&m));
    assert(m.last_resolution.foul == KB_FOUL_WRONG_FIRST_BALL);
    assert(m.last_resolution.ball_in_hand);
    assert(m.current_player == 1 && m.phase == KB_PHASE_BALL_IN_HAND);
}

static void test_mixed_groups_leave_table_open(void) {
    kb_match m; begin_aim(&m); m.shot_number = 1; m.phase = KB_PHASE_AIM;
    assert(kb_match_begin_shot(&m, UINT8_MAX));
    assert(kb_match_record_event(&m, event(KB_JOURNAL_EVENT_BALL_CONTACT, 0, 3, 1)));
    assert(kb_match_record_event(&m, event(KB_JOURNAL_EVENT_POCKET, 3, 0, 2)));
    assert(kb_match_record_event(&m, event(KB_JOURNAL_EVENT_POCKET, 10, 1, 3)));
    assert(kb_match_finish_shot(&m));
    assert(m.last_resolution.legal && m.last_resolution.continue_turn);
    assert(m.group[0] == KB_GROUP_OPEN && m.group[1] == KB_GROUP_OPEN);
    assert(m.current_player == 0 && m.phase == KB_PHASE_AIM);
}

static void test_continuation_requires_own_group_pocket(void) {
    kb_match m; begin_aim(&m); m.shot_number = 2; m.phase = KB_PHASE_AIM;
    m.group[0] = KB_GROUP_SOLIDS; m.group[1] = KB_GROUP_STRIPES;
    assert(kb_match_begin_shot(&m, UINT8_MAX));
    assert(kb_match_record_event(&m, event(KB_JOURNAL_EVENT_BALL_CONTACT, 0, 3, 1)));
    assert(kb_match_record_event(&m, event(KB_JOURNAL_EVENT_POCKET, 10, 0, 2)));
    assert(kb_match_finish_shot(&m));
    assert(m.last_resolution.legal && !m.last_resolution.continue_turn);
    assert(m.current_player == 1 && m.phase == KB_PHASE_AIM);

    begin_aim(&m); m.shot_number = 2; m.phase = KB_PHASE_AIM;
    m.group[0] = KB_GROUP_SOLIDS; m.group[1] = KB_GROUP_STRIPES;
    assert(kb_match_begin_shot(&m, UINT8_MAX));
    assert(kb_match_record_event(&m, event(KB_JOURNAL_EVENT_BALL_CONTACT, 0, 3, 1)));
    assert(kb_match_record_event(&m, event(KB_JOURNAL_EVENT_POCKET, 10, 0, 2)));
    assert(kb_match_record_event(&m, event(KB_JOURNAL_EVENT_POCKET, 3, 1, 3)));
    assert(kb_match_finish_shot(&m));
    assert(m.last_resolution.legal && m.last_resolution.continue_turn);
    assert(m.current_player == 0 && m.phase == KB_PHASE_AIM);
}

static void test_wrong_ball_and_scratch(void) {
    kb_match m; begin_aim(&m); m.shot_number=2; m.phase=KB_PHASE_AIM;
    m.group[0]=KB_GROUP_SOLIDS; m.group[1]=KB_GROUP_STRIPES;
    assert(kb_match_begin_shot(&m,UINT8_MAX));
    assert(kb_match_record_event(&m,event(KB_JOURNAL_EVENT_BALL_CONTACT,0,10,1)));
    assert(kb_match_record_event(&m,event(KB_JOURNAL_EVENT_POCKET,0,0,2)));
    assert(kb_match_finish_shot(&m));
    assert(m.last_resolution.foul==KB_FOUL_SCRATCH && m.last_resolution.ball_in_hand);
}

static void test_eight_ball(void) {
    kb_match m;
    for (uint8_t pocket = 0; pocket < KB_POCKET_COUNT; ++pocket) {
        begin_aim(&m); m.shot_number=8; m.phase=KB_PHASE_AIM;
        m.group[0]=KB_GROUP_SOLIDS; m.group[1]=KB_GROUP_STRIPES; m.pocketed_mask=UINT16_C(0x00fe);
        assert(kb_match_begin_shot(&m,pocket));
        assert(kb_match_record_event(&m,event(KB_JOURNAL_EVENT_BALL_CONTACT,0,8,1)));
        assert(kb_match_record_event(&m,event(KB_JOURNAL_EVENT_POCKET,8,pocket,2)));
        assert(kb_match_finish_shot(&m));
        assert(m.phase==KB_PHASE_GAME_OVER && m.last_resolution.winner==0);

        begin_aim(&m); m.shot_number=8; m.phase=KB_PHASE_AIM;
        m.group[0]=KB_GROUP_SOLIDS; m.group[1]=KB_GROUP_STRIPES; m.pocketed_mask=UINT16_C(0x00fe);
        assert(kb_match_begin_shot(&m,(uint8_t)((pocket + 1u) % KB_POCKET_COUNT)));
        assert(kb_match_record_event(&m,event(KB_JOURNAL_EVENT_BALL_CONTACT,0,8,1)));
        assert(kb_match_record_event(&m,event(KB_JOURNAL_EVENT_POCKET,8,pocket,2)));
        assert(kb_match_finish_shot(&m));
        assert(m.phase==KB_PHASE_GAME_OVER && m.last_resolution.winner==1);
    }

    begin_aim(&m); m.shot_number=2; m.phase=KB_PHASE_AIM;
    m.group[0]=KB_GROUP_SOLIDS; m.group[1]=KB_GROUP_STRIPES;
    assert(kb_match_begin_shot(&m,3));
    assert(kb_match_record_event(&m,event(KB_JOURNAL_EVENT_BALL_CONTACT,0,8,1)));
    assert(kb_match_record_event(&m,event(KB_JOURNAL_EVENT_POCKET,8,3,2)));
    assert(kb_match_finish_shot(&m)); assert(m.last_resolution.winner==1);
}

static void test_ball_in_hand(void) {
    kb_match match;
    double xy[KB_BALL_COUNT][2]={{0}}; xy[1][0]=0.2;
    assert(kb_ball_in_hand_position_valid(0,0,.028575,0.635,1.27,xy,UINT16_C(0x0002)));
    assert(!kb_ball_in_hand_position_valid(.2,0,.028575,.635,1.27,xy,UINT16_C(0x0002)));
    assert(!kb_ball_in_hand_position_valid(.63,0,.028575,.635,1.27,xy,0));
    kb_match_init(&match,1); match.phase=KB_PHASE_BALL_IN_HAND;
    assert(kb_match_place_cue_ball(&match)); assert(match.phase==KB_PHASE_AIM);
    assert(!kb_match_place_cue_ball(&match));
}

static void test_replay(void) {
    kb_match m; kb_match_init(&m,42); uint64_t h=kb_match_hash(&m); assert(h && h==kb_match_hash(&m));
    kb_replay r={0}, decoded;kb_game_replay_init(&r,42);
    kb_replay_record rec={0};rec.command.power=1;rec.pre_hash=h;rec.post_hash=h+1;rec.resolution.foul=KB_FOUL_NO_CONTACT;rec.resolution.ball_in_hand=true;rec.resolution.winner=UINT8_MAX;
    assert(kb_replay_append(&r,&rec)); uint8_t bytes[256];size_t n=0;
    assert(kb_replay_encode(&r,bytes,sizeof(bytes),&n));assert(n==KB_REPLAY_HEADER_SIZE+KB_REPLAY_RECORD_SIZE);
    assert(kb_replay_decode(bytes,n,&decoded));assert(decoded.count==1);assert(decoded.header.rack_seed==42);assert(decoded.records[0].pre_hash==h);
    assert(!kb_replay_decode(bytes,n-1,&decoded));bytes[n-1]=1;assert(!kb_replay_decode(bytes,n,&decoded));
    rec.command.elevation=12001;assert(!kb_replay_record_valid(&rec)&&!kb_replay_append(&r,&rec));
    rec.command.elevation=0;rec.has_cue_placement=false;rec.cue_x=.1;assert(!kb_replay_record_valid(&rec));
    rec.cue_x=0;rec.resolution.legal=true;assert(!kb_replay_record_valid(&rec));
    rec.resolution.foul=KB_FOUL_NONE;rec.resolution.ball_in_hand=true;assert(!kb_replay_record_valid(&rec));
    rec.resolution.foul=KB_FOUL_WRONG_FIRST_BALL;rec.resolution.legal=false;rec.resolution.ball_in_hand=false;
    rec.resolution.game_over=true;rec.resolution.winner=1;assert(kb_replay_record_valid(&rec));
    rec.resolution.legal=false;r.records[0]=rec;r.header.physics_hash^=1;assert(!kb_replay_header_valid(&r.header));
    assert(kb_replay_encoded_size(&r)==0&&!kb_replay_encode(&r,bytes,sizeof bytes,&n));
}

int main(void) {
    test_shot_quantization(); test_rack(); test_illegal_break(); test_assignment_and_continuation();
    test_open_table_eight_is_wrong_first_ball(); test_mixed_groups_leave_table_open();
    test_continuation_requires_own_group_pocket(); test_wrong_ball_and_scratch();
    test_eight_ball(); test_ball_in_hand(); test_replay();
    puts("rules/replay tests passed"); return 0;
}
