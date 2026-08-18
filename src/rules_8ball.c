#include "kb_match.h"

#include <math.h>
#include <string.h>

static kb_group ball_group(uint8_t id) {
    if (id >= 1 && id <= 7) return KB_GROUP_SOLIDS;
    if (id >= 9 && id <= 15) return KB_GROUP_STRIPES;
    return KB_GROUP_OPEN;
}

static bool group_cleared(uint16_t mask, kb_group group) {
    const uint16_t solids = UINT16_C(0x00fe);
    const uint16_t stripes = UINT16_C(0xfe00);
    return (mask & (group == KB_GROUP_SOLIDS ? solids : stripes)) ==
           (group == KB_GROUP_SOLIDS ? solids : stripes);
}

bool kb_rules_resolve_8ball(const kb_match *m, const kb_shot_journal *j,
                            kb_shot_resolution *out) {
    if (m == NULL || j == NULL || out == NULL || j->shooter > 1) return false;
    memset(out, 0, sizeof(*out));
    out->winner = UINT8_MAX;
    uint16_t pocketed = 0;
    uint16_t object_rail_mask = 0;
    bool eight = false;
    kb_group first_pocket_group = KB_GROUP_OPEN;
    for (uint16_t i = 0; i < j->event_count; ++i) {
        const kb_journal_event *e = &j->events[i];
        if (e->kind == KB_JOURNAL_EVENT_CUSHION && e->ball_a != 0 && e->ball_a < KB_BALL_COUNT)
            object_rail_mask |= (uint16_t)(UINT16_C(1) << e->ball_a);
        if (e->kind == KB_JOURNAL_EVENT_POCKET && e->ball_a < KB_BALL_COUNT) {
            pocketed |= (uint16_t)(UINT16_C(1) << e->ball_a);
            if (e->ball_a == 8) eight = true;
            if (first_pocket_group == KB_GROUP_OPEN)
                first_pocket_group = ball_group(e->ball_a);
        }
    }
    out->pocketed_mask = pocketed;
    kb_foul foul = KB_FOUL_NONE;
    if (j->solver_exhausted || j->invalid_state) foul = KB_FOUL_INVALID_AUTHORITY;
    else if (j->cue_scratch || (pocketed & 1u) != 0) foul = KB_FOUL_SCRATCH;
    else if (j->first_object == UINT8_MAX) foul = KB_FOUL_NO_CONTACT;
    else if (j->is_break && (pocketed & UINT16_C(0xfffe)) == 0) {
        unsigned object_rails = 0;
        for (uint8_t id = 1; id < KB_BALL_COUNT; ++id)
            if ((object_rail_mask & (UINT16_C(1) << id)) != 0) ++object_rails;
        if (object_rails < 4) foul = KB_FOUL_ILLEGAL_BREAK;
    }
    else if (!j->is_break && m->group[j->shooter] != KB_GROUP_OPEN &&
             !group_cleared(m->pocketed_mask, m->group[j->shooter]) &&
             ball_group(j->first_object) != m->group[j->shooter]) foul = KB_FOUL_WRONG_FIRST_BALL;
    else if (!j->is_break && m->group[j->shooter] != KB_GROUP_OPEN &&
             group_cleared(m->pocketed_mask, m->group[j->shooter]) && j->first_object != 8)
        foul = KB_FOUL_WRONG_FIRST_BALL;
    else if (!j->rail_or_pocket_after_contact) foul = KB_FOUL_NO_RAIL_OR_POCKET;
    out->foul = foul;
    out->legal = foul == KB_FOUL_NONE;
    out->ball_in_hand = !out->legal;
    if (eight) {
        const bool cleared = m->group[j->shooter] != KB_GROUP_OPEN &&
                             group_cleared(m->pocketed_mask, m->group[j->shooter]);
        bool called = false;
        for (uint16_t i = 0; i < j->event_count; ++i)
            if (j->events[i].kind == KB_JOURNAL_EVENT_POCKET && j->events[i].ball_a == 8 &&
                j->events[i].ball_b_or_static == j->called_pocket) called = true;
        out->game_over = true;
        out->winner = (out->legal && !j->is_break && cleared && called) ? j->shooter :
                                                                       (uint8_t)(1u - j->shooter);
        out->continue_turn = false;
        return true;
    }
    if (out->legal && !j->is_break && m->group[0] == KB_GROUP_OPEN &&
        first_pocket_group != KB_GROUP_OPEN) out->assigned_group = first_pocket_group;
    out->continue_turn = out->legal && (pocketed & UINT16_C(0xfffe)) != 0;
    return true;
}

bool kb_ball_in_hand_position_valid(double x, double y, double r, double hw, double hl,
                                    double xy[KB_BALL_COUNT][2], uint16_t active) {
    if (!isfinite(x) || !isfinite(y) || !isfinite(r) || r <= 0 || hw <= r || hl <= r ||
        fabs(x) > hw - r || fabs(y) > hl - r) return false;
    const double minimum2 = 4.0 * r * r;
    for (uint8_t id = 1; id < KB_BALL_COUNT; ++id) if ((active & (UINT16_C(1) << id)) != 0) {
        const double dx = x - xy[id][0], dy = y - xy[id][1];
        if (!isfinite(xy[id][0]) || !isfinite(xy[id][1]) || dx * dx + dy * dy < minimum2) return false;
    }
    return true;
}
