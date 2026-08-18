#include "kb_match.h"
#include "kb_table.h"

#include <string.h>

static uint64_t rack_random(uint64_t *state) {
    uint64_t x = *state;
    if (x == 0) x = UINT64_C(0x9e3779b97f4a7c15);
    x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
    *state = x;
    return x * UINT64_C(2685821657736338717);
}

void kb_rack_order(uint64_t seed, uint8_t balls[15]) {
    uint8_t pool[11];
    size_t count = 0;
    uint64_t state = seed;
    const bool solid_left = (rack_random(&state) & 1u) != 0;
    balls[0] = 1; balls[4] = 8;
    balls[10] = solid_left ? 2 : 9;
    balls[14] = solid_left ? 9 : 2;
    for (uint8_t id = 3; id <= 15; ++id)
        if (id != 8 && id != 9) pool[count++] = id;
    for (size_t i = count; i > 1; --i) {
        const size_t j = (size_t)(rack_random(&state) % i);
        const uint8_t temporary = pool[i - 1]; pool[i - 1] = pool[j]; pool[j] = temporary;
    }
    count = 0;
    for (size_t slot = 0; slot < 15; ++slot)
        if (slot != 0 && slot != 4 && slot != 10 && slot != 14) balls[slot] = pool[count++];
}

void kb_match_init(kb_match *m, uint64_t seed) {
    memset(m, 0, sizeof(*m)); m->phase = KB_PHASE_RACKED; m->rack_seed = seed;
    m->journal.first_object = UINT8_MAX; m->journal.called_pocket = UINT8_MAX;
}

bool kb_match_transition(kb_match *m, kb_match_phase n) {
    if (m == NULL) return false;
    bool ok = false;
    switch (m->phase) {
    case KB_PHASE_TITLE: ok = n == KB_PHASE_MODE_SELECT; break;
    case KB_PHASE_MODE_SELECT: ok = n == KB_PHASE_RACKED || n == KB_PHASE_TITLE; break;
    case KB_PHASE_RACKED: ok = n == KB_PHASE_BREAK_AIM; break;
    case KB_PHASE_BREAK_AIM: case KB_PHASE_AIM: case KB_PHASE_BALL_IN_HAND:
        ok = n == KB_PHASE_SHOT_IN_MOTION; break;
    case KB_PHASE_SHOT_IN_MOTION: ok = n == KB_PHASE_RESOLVE_SHOT; break;
    case KB_PHASE_RESOLVE_SHOT: ok = n == KB_PHASE_AIM || n == KB_PHASE_BALL_IN_HAND || n == KB_PHASE_GAME_OVER; break;
    case KB_PHASE_PAUSED: ok = false; break;
    case KB_PHASE_GAME_OVER: ok = n == KB_PHASE_RACKED || n == KB_PHASE_REPLAY_VIEW; break;
    case KB_PHASE_REPLAY_VIEW: ok = n == KB_PHASE_TITLE || n == KB_PHASE_GAME_OVER; break;
    }
    if (ok) m->phase = n;
    return ok;
}

bool kb_match_pause(kb_match *m) {
    if (m == NULL || m->phase == KB_PHASE_PAUSED || m->phase == KB_PHASE_GAME_OVER) return false;
    m->paused_phase = m->phase; m->phase = KB_PHASE_PAUSED; return true;
}
bool kb_match_resume(kb_match *m) {
    if (m == NULL || m->phase != KB_PHASE_PAUSED) return false;
    m->phase = m->paused_phase; return true;
}

bool kb_match_place_cue_ball(kb_match *m) {
    if (m == NULL || m->phase != KB_PHASE_BALL_IN_HAND) return false;
    m->phase = KB_PHASE_AIM;
    return true;
}

bool kb_match_begin_shot(kb_match *m, uint8_t called) {
    if (m == NULL || (m->phase != KB_PHASE_BREAK_AIM && m->phase != KB_PHASE_AIM &&
                      m->phase != KB_PHASE_BALL_IN_HAND) ||
        (called != UINT8_MAX && called >= KB_POCKET_COUNT)) return false;
    memset(&m->journal, 0, sizeof(m->journal));
    m->journal.shooter = m->current_player; m->journal.first_object = UINT8_MAX;
    m->journal.called_pocket = called; m->journal.is_break = m->shot_number == 0;
    m->journal.pre_group[0] = m->group[0]; m->journal.pre_group[1] = m->group[1];
    m->phase = KB_PHASE_SHOT_IN_MOTION; return true;
}

bool kb_match_record_event(kb_match *m, kb_journal_event e) {
    if (m == NULL || m->phase != KB_PHASE_SHOT_IN_MOTION || e.kind > KB_JOURNAL_EVENT_POCKET ||
        e.ball_a >= KB_BALL_COUNT) return false;
    if ((e.kind == KB_JOURNAL_EVENT_BALL_CONTACT && e.ball_b_or_static >= KB_BALL_COUNT) ||
        (e.kind == KB_JOURNAL_EVENT_POCKET && e.ball_b_or_static >= KB_POCKET_COUNT)) return false;
    if (m->journal.event_count != 0) {
        const kb_journal_event *p = &m->journal.events[m->journal.event_count - 1];
        if (e.tick < p->tick || (e.tick == p->tick && e.subtick < p->subtick)) return false;
        /* A ball resting numerically on the same contact can report the same
           pair on adjacent authority ticks.  One ordered contact is enough
           for 8-ball adjudication; coalescing prevents a bounded journal from
           being consumed by a single rail or touching pair. */
        if (e.kind != KB_JOURNAL_EVENT_POCKET && e.kind == p->kind &&
            e.ball_a == p->ball_a && e.ball_b_or_static == p->ball_b_or_static)
            return true;
    }
    /* The authority journal stores the rule-significant contact history, not
       an unbounded collision trace.  Only the first cue/object contact is
       adjudicated, and break legality needs at most one rail contact per
       object ball.  Pocket events remain fully ordered and unique. */
    if (e.kind == KB_JOURNAL_EVENT_BALL_CONTACT &&
        m->journal.first_object != UINT8_MAX) return true;
    if (e.kind == KB_JOURNAL_EVENT_CUSHION) {
        for (uint16_t i=0;i<m->journal.event_count;++i)
            if (m->journal.events[i].kind == KB_JOURNAL_EVENT_CUSHION &&
                m->journal.events[i].ball_a == e.ball_a) {
                if (m->journal.first_object != UINT8_MAX)
                    m->journal.rail_or_pocket_after_contact=true;
                return true;
            }
    }
    if (m->journal.event_count == KB_MAX_JOURNAL_EVENTS) return false;
    m->journal.events[m->journal.event_count++] = e;
    if (e.kind == KB_JOURNAL_EVENT_BALL_CONTACT && m->journal.first_object == UINT8_MAX) {
        if (e.ball_a == 0 && e.ball_b_or_static != 0) m->journal.first_object = e.ball_b_or_static;
        else if (e.ball_b_or_static == 0 && e.ball_a != 0) m->journal.first_object = e.ball_a;
    }
    if (m->journal.first_object != UINT8_MAX && (e.kind == KB_JOURNAL_EVENT_CUSHION || e.kind == KB_JOURNAL_EVENT_POCKET))
        m->journal.rail_or_pocket_after_contact = true;
    if (e.kind == KB_JOURNAL_EVENT_POCKET && e.ball_a == 0) m->journal.cue_scratch = true;
    return true;
}

bool kb_match_finish_shot(kb_match *m) {
    if (m == NULL || m->phase != KB_PHASE_SHOT_IN_MOTION) return false;
    m->phase = KB_PHASE_RESOLVE_SHOT;
    kb_shot_resolution r;
    if (!kb_rules_resolve_8ball(m, &m->journal, &r)) return false;
    m->last_resolution = r; m->pocketed_mask |= (uint16_t)(r.pocketed_mask & UINT16_C(0xfffe));
    if (r.assigned_group != KB_GROUP_OPEN) {
        m->group[m->current_player] = r.assigned_group;
        m->group[1u - m->current_player] = r.assigned_group == KB_GROUP_SOLIDS ? KB_GROUP_STRIPES : KB_GROUP_SOLIDS;
    }
    ++m->shot_number;
    if (r.game_over) m->phase = KB_PHASE_GAME_OVER;
    else if (r.ball_in_hand) { m->current_player ^= 1u; m->phase = KB_PHASE_BALL_IN_HAND; }
    else if (r.continue_turn) m->phase = KB_PHASE_AIM;
    else { m->current_player ^= 1u; m->phase = KB_PHASE_AIM; }
    return true;
}
