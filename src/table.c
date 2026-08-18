#include "kb_table.h"

#include <math.h>
#include <stddef.h>

bool kb_table_pocket_center(uint8_t pocket_id, double half_width,
                            double half_length, double *x, double *y) {
    static const int8_t coordinates[KB_POCKET_COUNT][2] = {
        {-1, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {1, 1}
    };
    if (pocket_id >= KB_POCKET_COUNT || x == NULL || y == NULL ||
        !isfinite(half_width) || !isfinite(half_length) ||
        half_width <= 0.0 || half_length <= 0.0) return false;
    *x = (double)coordinates[pocket_id][0] * half_width;
    *y = (double)coordinates[pocket_id][1] * half_length;
    return true;
}

static bool dimensions_valid(double hw, double hl, double ball_radius,
                             double pocket_radius) {
    return isfinite(hw) && isfinite(hl) && isfinite(ball_radius) &&
           isfinite(pocket_radius) && hw > pocket_radius &&
           hl > pocket_radius && ball_radius > 0.0 &&
           pocket_radius > ball_radius;
}

bool kb_table_cushion_segment(uint8_t id, double hw, double hl,
                              double ball_radius, double pocket_radius,
                              kb_table_segment *out) {
    double corner_gap, side_gap, xl, yl;
    if (out == NULL || id >= KB_CUSHION_SEGMENT_COUNT ||
        !dimensions_valid(hw, hl, ball_radius, pocket_radius)) return false;
    corner_gap = pocket_radius * KB_TABLE_V1_CORNER_GAP_SCALE;
    side_gap = pocket_radius * KB_TABLE_V1_SIDE_GAP_SCALE;
    xl = hw - ball_radius;
    yl = hl - ball_radius;
    switch (id) {
    case 0: *out=(kb_table_segment){-hw+corner_gap,-yl, hw-corner_gap,-yl,0,1}; break;
    case 1: *out=(kb_table_segment){-hw+corner_gap, yl, hw-corner_gap, yl,0,-1}; break;
    case 2: *out=(kb_table_segment){-xl,-hl+corner_gap,-xl,-side_gap,1,0}; break;
    case 3: *out=(kb_table_segment){-xl, side_gap,-xl, hl-corner_gap,1,0}; break;
    case 4: *out=(kb_table_segment){ xl,-hl+corner_gap, xl,-side_gap,-1,0}; break;
    default:*out=(kb_table_segment){ xl, side_gap, xl, hl-corner_gap,-1,0}; break;
    }
    return true;
}

bool kb_table_cushion_jaw(uint8_t id, double hw, double hl,
                          double pocket_radius, kb_table_jaw *out) {
    double corner_gap, side_gap;
    if (out == NULL || id >= KB_CUSHION_JAW_COUNT ||
        !dimensions_valid(hw, hl, pocket_radius * 0.5, pocket_radius)) return false;
    corner_gap = pocket_radius * KB_TABLE_V1_CORNER_GAP_SCALE;
    side_gap = pocket_radius * KB_TABLE_V1_SIDE_GAP_SCALE;
    switch (id) {
    case 0: *out=(kb_table_jaw){-hw+corner_gap,-hl}; break;
    case 1: *out=(kb_table_jaw){ hw-corner_gap,-hl}; break;
    case 2: *out=(kb_table_jaw){-hw+corner_gap, hl}; break;
    case 3: *out=(kb_table_jaw){ hw-corner_gap, hl}; break;
    case 4: *out=(kb_table_jaw){-hw,-hl+corner_gap}; break;
    case 5: *out=(kb_table_jaw){-hw,-side_gap}; break;
    case 6: *out=(kb_table_jaw){-hw, side_gap}; break;
    case 7: *out=(kb_table_jaw){-hw, hl-corner_gap}; break;
    case 8: *out=(kb_table_jaw){ hw,-hl+corner_gap}; break;
    case 9: *out=(kb_table_jaw){ hw,-side_gap}; break;
    case 10:*out=(kb_table_jaw){ hw, side_gap}; break;
    default:*out=(kb_table_jaw){ hw, hl-corner_gap}; break;
    }
    return true;
}

double kb_table_pocket_capture_radius(double ball_radius, double pocket_radius) {
    double capture;
    if (!isfinite(ball_radius) || !isfinite(pocket_radius) || ball_radius <= 0.0 ||
        pocket_radius <= ball_radius) return 0.0;
    capture = pocket_radius - ball_radius * KB_TABLE_V1_CAPTURE_RADIUS_BALL_SCALE;
    return capture > ball_radius ? capture : ball_radius;
}
