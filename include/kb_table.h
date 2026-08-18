#ifndef KB_TABLE_H
#define KB_TABLE_H

#include <stdbool.h>
#include <stdint.h>

#define KB_POCKET_COUNT 6u
#define KB_CUSHION_SEGMENT_COUNT 6u
#define KB_CUSHION_JAW_COUNT 12u
#define KB_TABLE_V1_CORNER_GAP_SCALE 1.12
#define KB_TABLE_V1_SIDE_GAP_SCALE 1.18
#define KB_TABLE_V1_CAPTURE_RADIUS_BALL_SCALE 0.28

/* Stable pocket IDs, viewed with negative Y at the foot of the table. */
typedef enum kb_pocket_id {
    KB_POCKET_FOOT_LEFT = 0,
    KB_POCKET_FOOT_RIGHT = 1,
    KB_POCKET_SIDE_LEFT = 2,
    KB_POCKET_SIDE_RIGHT = 3,
    KB_POCKET_HEAD_LEFT = 4,
    KB_POCKET_HEAD_RIGHT = 5
} kb_pocket_id;

typedef struct kb_table_segment {
    double x0, y0, x1, y1;
    double nx, ny;
} kb_table_segment;

typedef struct kb_table_jaw {
    double x, y;
} kb_table_jaw;

bool kb_table_pocket_center(uint8_t pocket_id, double table_half_width,
                            double table_half_length, double *x, double *y);
bool kb_table_cushion_segment(uint8_t segment_id, double table_half_width,
                              double table_half_length, double ball_radius,
                              double pocket_radius, kb_table_segment *segment);
bool kb_table_cushion_jaw(uint8_t jaw_id, double table_half_width,
                          double table_half_length, double pocket_radius,
                          kb_table_jaw *jaw);
double kb_table_pocket_capture_radius(double ball_radius, double pocket_radius);

#endif
